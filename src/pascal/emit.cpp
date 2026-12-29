// MIT License, see LICENSE
#include "pascal/groups.h"
#include "support/diag.h"

namespace Ftl::Pascal {

String param_type(const Param& p) {
    if (p.type->kind == Kind::Untyped) return p.pass == Pass::Const ? "const void*" : "void*";
    String cpp = p.type->cpp;
    if (p.type->kind == Kind::Open) return cpp;
    if (p.pass == Pass::Var || p.pass == Pass::Out) return cpp + "&";
    if (p.pass == Pass::ConstRef || (p.pass == Pass::Const && !p.type->ordinal() && !p.type->pointer() &&
        !p.type->real() && p.type->kind != Kind::Proc)) return cpp + " const&";
    return cpp;
}

// The pointer through which a method reaches its object.
static String self_type(Routine* r) {
    if (r->class_method) return "PsVmt*";
    if (r->owner->kind != Kind::Helper) return r->owner->tag + "*";
    return r->owner->base->cpp + (r->owner->record_receiver() ? "*" : "");
}

static String parameter_list(Routine* r, bool names) {
    String args;
    if (r->owner && !r->is_static) {
        args = self_type(r);
        if (names) args += " ps_self";
    }
    for (auto& p : r->params) {
        if (!args.empty()) args += ",";
        args += param_type(p);
        if (names) args += " " + r->scope->local(p.name)->cpp;
    }
    if (r->varargs) args += args.empty() ? "..." : ",...";
    return "(" + args + ")";
}

// C++ permits unwinding from [[noreturn]], while the Pascal directive
// forbids an escaping raise. A routine starting with an unconditional
// raise still satisfies the C++ contract, including across unit boundaries.
static bool never_returns(const Routine* r) {
    if (r->no_return) return true;
    if (!r->body) return false;
    const Token& first = r->body.begin[1]; // after begin
    return first.kind == TK::Id && !first.escaped && first.text() == "raise";
}

String Compiler::signature(Routine* r, bool names) {
    String prefix = never_returns(r) ? "[[noreturn]] " : "";
    if (r->no_inline) prefix += "[[gnu::noinline]] ";
    else if (r->share_body()) prefix += "inline ";
    return prefix + r->result->cpp + " " + r->cpp + parameter_list(r, names);
}

static void validate_external(At at, const String& name) {
    if (name.empty() || (name.front() >= '0' && name.front() <= '9'))
        error(*at, "invalid native identifier '" + name + "'");
    for (char ch : name)
        if (!(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z') &&
            !(ch >= '0' && ch <= '9') && ch != '_') error(*at, "invalid native identifier '" + name + "'");
}

String Compiler::prototype(Routine* r) {
    if (r->owner && (!r->owner->objc_name.empty() || r->owner->kind == Kind::Interface)) return {};
    if (!r->external) return signature(r, false) + ";\n";
    auto* unit = r->sym->scope->module;
    if (r->cpp.starts_with("ps_") && (r->owner == b.object || !unit || unit->builtin)) return {};
    validate_external(r->at, r->cpp);
    return "extern \"C\" " + signature(r, false) + ";\n";
}

String Compiler::emit_scope(Scope* s, bool global, String* imports) {
    String out;
    for (auto* v : s->vars) {
        if (v->role == Role::Const && !v->typed_const) continue;
        if (!v->external_name.empty()) {
            validate_external(v->at, v->external_name);
            String decl = "extern \"C\" " + v->type->cpp + " " + v->cpp + ";\n";
            out += decl;
            if (imports) *imports += decl;
            continue;
        }
        if (v->absolute) continue;
        if (v->boxed) {
            out += v->box_reference() + "\n";
            if (!v->init.empty()) out += v->cpp + "=" + v->init + ";\n";
            continue;
        }
        if (imports) {
            *imports += "extern ";
            if (v->threadvar) *imports += "thread_local ";
            *imports += v->type->cpp + " " + v->cpp + ";\n";
        }
        if (v->threadvar) out += "thread_local ";
        else if (!global && v->typed_const) out += "static ";
        out += v->type->cpp + " " + v->cpp;
        if (!v->init.empty()) {
            if (global && v->init.find("[&]") != String::npos) out += " = [](){return " + v->init + ";}()";
            else out += " = " + v->init;
        } else out += "{}";
        out += ";\n";
    }
    return out;
}

static bool owns_storage(Symbol* v) {
    return v->type->managed && !v->boxed && !v->threadvar && !v->absolute && v->external_name.empty()
        && (v->role == Role::Var || v->typed_const);
}

static String local_cleanup(Routine* r) {
    // Strings alone have no user-visible release hooks. Keep ordinary C++
    // destructors there. An interface destructor can inspect other locals,
    // so order all owned parameters and variables in that scope explicitly.
    FinalizationOrder order;
    for (auto& p : r->params)
        if (p.pass == Pass::Value) order.add(p.type);
    for (auto* v : r->scope->vars)
        if (!v->typed_const && owns_storage(v)) order.add(v->type);
    if (!order.required()) return {};
    String out;
    auto guard = [&](Symbol* v) {
        out += "PsOrderedClear<" + v->type->cpp + "> " + v->cpp + "_clear{" + v->cpp + "};\n";
    };
    auto& vars = r->scope->vars;
    for (usize i = vars.size(); i; --i) {
        auto* v = vars[i - 1];
        if (!v->typed_const && owns_storage(v)) guard(v);
    }
    for (usize i = r->params.size(); i; --i) {
        auto& p = r->params[i - 1];
        if (p.pass == Pass::Value && p.type->managed && !r->scope->local(p.name)->boxed) guard(r->scope->local(p.name));
    }
    return out;
}

static bool is_self(Symbol* s) { return s->scope->owner && s->name == "self"; }

// Storage shared by a call and the closures it creates.
String Compiler::box_type(Routine* r) {
    String out = "struct " + r->cpp + "_boxed{int ps_refs=1;\n";
    for (auto* s : r->boxed) {
        if (is_self(s)) out += self_type(s->frame()) + " ps_self;\n";
        else if (s->typed_const) out += s->type->cpp + "* " + s->cpp + "_static;\n";
        else out += s->type->cpp + " " + s->cpp + "{};\n";
    }
    return out + "};\n";
}

// Rebind the names of boxed storage at the start of a closure's body.
// Other nested routines reach it through the frame of their parent.
static String unbox(Routine* r) {
    String out;
    if (!r->anonymous) return out;
    for (auto* s : r->outer) {
        String box = s->frame()->cpp + "_box->";
        if (is_self(s)) out += "auto ps_self=" + box + "ps_self;\n";
        else if (s->typed_const) out += "auto& " + s->cpp + "=*" + box + s->cpp + "_static;\n";
        else out += s->box_reference() + "\n";
    }
    return out;
}

// Every closure is a local class holding the boxes of the calls around it.
// Its definition stays inside the expression that creates it.
String Compiler::closure(Routine* r, Type* t, bool plain) {
    Vec<Routine*> owners;
    if (plain && !r->outer.empty())
        error(*r->at, "an anonymous routine that uses enclosing variables needs a function reference type");
    String text = emit_routine(r);
    for (auto* s : r->outer) {
        Routine* owner = s->frame();
        s->boxed = true;
        if (!contains(owner->boxed, s)) owner->boxed.push_back(s);
        if (!contains(owners, owner)) owners.push_back(owner);
        for (const auto& p : owner->params)
            if (p.name == s->name && (p.pass == Pass::Var || p.pass == Pass::Out || p.type->kind == Kind::Open || p.type == b.untyped))
                error(*r->at, "an anonymous routine cannot capture parameter '" + s->name + "'", p.at, "declared here");
    }
    for (auto* owner : owners)
        for (auto* q = r->parent; q != owner; q = q->parent)
            if (!contains(q->boxes, owner)) q->boxes.push_back(owner);
    String args, names, fields, init;
    for (usize i = 0; i < r->params.size(); ++i) {
        String name = "a" + std::to_string(i);
        args += "," + param_type(r->params[i]) + " " + name;
        names += (i ? "," : "") + name;
    }
    String base = "PsClosure<" + r->result->cpp;
    for (const Param& p : r->params) base += "," + param_type(p);
    base += ">";
    String name = r->cpp + "_closure";
    for (auto* owner : owners) {
        String box = owner->cpp + "_box";
        fields += "PsBox<" + owner->cpp + "_boxed> " + box + ";\n";
        init += "," + box;
    }
    String out = "([&]{struct " + name + ":" + base + "{\n" + fields + text;
    if (plain) {
        // Without any captured state a call only needs an empty closure.
        out += "static " + r->result->cpp + " plain(" + (args.empty() ? args : args.substr(1)) + "){" + name +
               " self{};return self." + r->cpp + "(" + names + ");}\n";
        return out + "};return &" + name + "::plain;}())";
    }
    out += "static " + r->result->cpp + " enter(" + base + "* self" + args + "){return ((" + name + "*)self)->" + r->cpp + "(" + names + ");}\n";
    out += "static void destroy(" + base + "* self){delete (" + name + "*)self;}\n";
    return out + "};return " + t->cpp + "(new " + name + "{{&" + name + "::enter,&" + name + "::destroy}" + init + "});}())";
}

String Compiler::emit_routine(Routine* r) {
    if (!r->body) {
        if (r->external || r->abstract || (r->owner && (!r->owner->objc_name.empty() || r->owner->kind == Kind::Interface))) return {};
        error(*r->at, "missing body of '" + r->name + "'");
    }
    // Bind children first to discover their captures, then the statements,
    // which can still move storage of this frame into its box.
    String methods, body;
    for (auto* child : r->children) methods += emit_routine(child);
    {
        Parser p(*this, r->scope, r->body);
        p.binding_limit = r->binding_limit;
        body = p.routine_body();
        if (!p.done()) p.fail("unexpected input in routine body");
    }
    String out = unbox(r);
    String cell = r->cpp + "_result";
    if (!r->boxed.empty()) {
        out += box_type(r) + "PsBox<" + r->cpp + "_boxed> " + r->cpp + "_box(new " + r->cpp + "_boxed);\n";
        String shadow;
        for (auto* s : r->boxed) {
            String place = r->cpp + "_box->";
            if (is_self(s)) out += place + "ps_self=ps_self;\n";
            else for (const auto& p : r->params) if (p.name == s->name) {
                out += place + s->cpp + "=" + s->cpp + ";\n";
                shadow += s->box_reference() + "\n";
            }
        }
        // References to boxed parameters hide the originals.
        out += "{\n" + shadow;
    }
    if (r->result != b.nothing) {
        auto* result = r->scope->local("result");
        out += result && result->boxed ? result->box_reference() + "\n" : r->result->cpp + " " + cell + "{};\n";
    }
    for (auto& p : r->params) {
        auto name = r->scope->local(p.name)->cpp;
        if (p.type->kind == Kind::Open && p.pass == Pass::Value) {
            out += "auto " + name + "_copy=ps_copy(" + name + "); " + name + "=" + p.type->cpp + "(" + name + "_copy);\n";
        } else if (p.pass == Pass::Out && p.type->managed) {
            // Another argument may have repopulated this slot between
            // caller-side finalization and entry into the routine.
            out += name + ".ps_clear();\n";
        }
    }
    out += emit_scope(r->scope, false);
    for (auto* s : r->boxed)
        if (s->typed_const) out += r->cpp + "_box->" + s->cpp + "_static=&" + s->cpp + ";\n";
    out += local_cleanup(r);
    if (!r->children.empty()) {
        // One stack frame per invocation shares references across all
        // sibling methods.
        out += "struct " + r->cpp + "_frame{\n";
        String init;
        auto field = [&](const String& decl, const String& value) {
            out += decl + ";\n";
            if (!init.empty()) init += ",";
            init += value;
        };
        if (r->needs_parent) field(r->parent->cpp + "_frame& ps_parent", "*this");
        for (auto* s : r->captures) {
            // A record's Pascal Self is (*ps_self); capture the parameter
            // itself. decltype also preserves const and reference parameters.
            String name = is_self(s) ? "ps_self" : s->cpp;
            field("decltype(" + name + ")& " + name, name);
        }
        Vec<Routine*> boxes;
        for (auto* child : r->children) for (auto* owner : child->boxes)
            if (!contains(boxes, owner)) boxes.push_back(owner);
        for (auto* owner : boxes) field("PsBox<" + owner->cpp + "_boxed>& " + owner->cpp + "_box", owner->cpp + "_box");
        out += methods + "} " + r->cpp + "_env{" + init + "};\n";
    }
    out += body;
    // A reference can come from an inner routine as well as this body.
    for (auto* v : r->scope->vars)
        if (v->role == Role::Var && !v->referenced && !v->absolute && v->external_name.empty())
            warn_at(Warn::UnusedVariable, *v->at, "unused variable '" + v->at->spelling() + "'");
    out += "ps_return: ";
    // Both Exit and falling off the end must avoid returning into a caller
    // whose continuation may have been eliminated.
    if (never_returns(r))
        out += "fprintf(stderr,\"noreturn routine %s returned\\n\"," + quoted(r->at->spelling()) + ");exit(255);\n}";
    else out += r->result == b.nothing ? "return;\n}" : "return " + cell + ";\n}";
    if (!r->boxed.empty()) out += "}";
    String prefix;
    if (r->at->file) prefix += "\n#line " + std::to_string(r->at->line) + " " + quoted(*r->at->file) + "\n";
    return prefix + signature(r) + "{\n" + out + "\n";
}

static String emit_block(Compiler& compiler, Module* m, Range range, const String& name) {
    Parser p(compiler, m->impl, range);
    Routine main;
    main.main = true;
    main.result = compiler.b.nothing;
    main.scope = m->impl;
    p.proc = &main;
    String body = p.statement_list();
    if (!p.done()) p.fail("unexpected input in unit or program body");
    return "void " + name + "(){\n{\n" + body + "}\nps_return:return;\n}\n";
}

// The root object owns all compiled resources, even those declared by
// units. Keep the payload out of other objects' shared header and cache key.
static String emit_resources(Vec<Scanner::Resource>& entries) {
    if (entries.empty())
        return "static void* ps_resource_data(const PsStr&,const PsStr&,int64_t&){return nullptr;}\n";
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a.type != b.type) return a.type < b.type;
        if (a.name != b.name) return a.name < b.name;
        return a.language < b.language;
    });
    String out = "static const struct PsResource { const char *type,*name,*data; int64_t size; } ps_resources[]={\n";
    const Scanner::Resource* prev = nullptr;
    for (const auto& e : entries) {
        if (prev && prev->type == e.type && prev->name == e.name && prev->language == e.language)
            error(e.at, "duplicate resource '" + e.name + "' of type '" + e.type + "' for language " +
                  std::to_string(e.language), &prev->at, "first resource here");
        out += "{" + quoted(e.type) + "," + quoted(e.name) + "," + quoted(e.data) + ","
            + std::to_string(e.data.size()) + "},\n";
        prev = &e;
    }
    // A lookup without an explicit language selects the lowest language ID.
    out += R"pas(};
static void* ps_resource_data(const PsStr& type, const PsStr& name, int64_t& size) {
    size_t lo = 0, hi = sizeof(ps_resources) / sizeof(ps_resources[0]);
    const PsResource* match = nullptr;
    while (lo < hi) {
        size_t mid = lo + (hi-lo)/2;
        const auto& item = ps_resources[mid];
        int cmp = strcmp(item.type,type.data());
        if (!cmp) cmp = strcmp(item.name,name.data());
        if (!cmp) match = &item;
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    if (!match) return nullptr;
    size = match->size;
    return (void*)match->data;
}
)pas";
    return out;
}

Translation Compiler::build(bool separate) {
    Groups groups(*this, separate);
    Translation& result = groups.output;
    // Each body has an independent scope and a known end. Resume there
    // after a diagnostic instead of guessing how to resynchronize tokens.
    // Binding may append methods of a new specialization. Keep a cursor,
    // since any such append can invalidate iterators into functions.
    usize emitted = 0;
    auto emit_pending = [&]() {
        while (emitted < functions.size()) {
            auto* r = functions[emitted++];
            method_depth = r->specialization_depth;
            try { groups.routine(r); }
            catch (const Error&) { continue; }
        }
        method_depth = 0;
    };
    emit_pending();
    String startup;
    for (auto* m : order) {
        auto block = [&](Range range, const String& name) {
            groups.begin_unit(m, name);
            try {
                result.bodies[m->group] += emit_block(*this, m, range, name);
            } catch (const Error&) {}
        };
        // Finalize a unit's owned globals immediately after its explicit
        // finalization, before shutting down dependencies. The program's
        // globals are already live when its main block starts.
        String cleanup;
        for (Scope* scope : {m->exports, m->impl})
            for (auto* v : scope->vars)
                if (owns_storage(v)) cleanup += v->cpp + ".ps_clear();\n";
        String finish;
        if (m->finalization) {
            finish = m->prefix + "_fini";
            block(m->finalization, finish);
        }
        String close;
        for (auto* r : m->class_inits)
            if (r->destructor) close = r->cpp + "();\n" + close;
            else startup += r->cpp + "();\n";
        cleanup = close + cleanup;
        if (!cleanup.empty()) {
            if (!finish.empty()) cleanup = finish + "();\n" + cleanup;
            finish = m->prefix + "_clear";
            result.bodies[0] += "static void " + finish + "(){\n" + cleanup + "}\n";
        }
        if (!finish.empty()) finish = "ps_finish[ps_finish_count++] = &" + finish + ";\n";
        if (m->program) startup += finish;
        if (m->initialization) {
            block(m->initialization, m->prefix + "_init");
            startup += m->prefix + "_init();\n";
        }
        if (!m->program) startup += finish;
    }
    emit_pending();
    if (diag_errors()) diag_finish();
    if (heap_stats) result.header += "#define PS_TRACK_HEAP 1\n";
    result.header += runtime();
    if (units.contains("fpwritejpeg")) result.header += image_runtime();
    groups.finish();
    if (!scanner.resources.empty() || units.contains("classes"))
        result.definitions += emit_resources(scanner.resources);
    String& out = result.bodies[0];
    out += "\n#line 1 \"<Pascal startup>\"\nint main(int argc,char** argv){\nps_argc=argc;ps_argv=argv;\n";
    out += "static void (*finishers[" + std::to_string(order.size()) + "])();ps_finish=finishers;\n";
    out += "try { try {\n" + startup + "} catch (...) { ps_shutdown(); throw; }\n";
    out += "ps_shutdown();\n} catch (PsException& ex) {\n";
    out += "fprintf(stderr,\"Unhandled exception %s\",ex.object->vmt->name);\n";
    if (auto it = units.find("sysutils"); it != units.end()) {
        auto* exc = it->second->exports->local("exception");
        if (exc && exc->type->member("message")) {
            auto* t = exc->type;
            out += "if(ps_is(ex.object,&" + t->tag + "_vmt)) fprintf(stderr,\": %s\",((" + t->cpp + ")ex.object)->"
                + t->member("message")->cpp + ".data());\n";
        }
    }
    out += "fprintf(stderr,\"\\n\");return 217; }\nreturn ps_exitcode;\n}\n";
    if (options.verbose) std::fprintf(stderr, "Pascal: %zu modules, %zu routines\n", modules.size(), functions.size());
    return std::move(result);
}

} // namespace Ftl::Pascal
