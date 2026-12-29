// MIT License, see LICENSE
#include "pascal/model.h"
#include "support/diag.h"

namespace Ftl::Pascal {

// This prelude is compiled with the program. No runtime source search path
// or Pascal installation is consulted when the compiler is run.
String runtime() {
    return R"pas(
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cerrno>
#include <ctime>
#include <limits>
#include <new>
#include <initializer_list>
#include <type_traits>
#include <exception>
#include <stdexcept>
#include <mutex>
)pas"
#include "pascal/rtl/heap.inc"
#include "pascal/rtl/values.inc"
#include "pascal/rtl/numbers.inc"
#include "pascal/rtl/objects.inc"
#include "pascal/rtl/intrinsics.inc"
#include "pascal/rtl/library.inc"
#include "pascal/rtl/platform.inc"
    ;
}

String param_type(const Param& p) {
    if (p.type->kind == Kind::Untyped) return p.pass == Pass::Const ? "const void*" : "void*";
    String cpp = p.type->cpp;
    if (p.type->kind == Kind::Open) return cpp;
    if (p.pass == Pass::Var || p.pass == Pass::Out) return cpp + "&";
    if (p.pass == Pass::ConstRef || (p.pass == Pass::Const && !p.type->ordinal() && !p.type->pointer() &&
        !p.type->real() && p.type->kind != Kind::Proc)) return cpp + " const&";
    return cpp;
}

static String parameter_list(Routine* r, bool names) {
    String args;
    if (r->owner && !r->is_static) {
        args = r->class_method ? "PsVmt*" : r->owner->kind == Kind::Helper
            ? r->owner->base->cpp + "*" : r->owner->tag + "*";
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
    return v->type->managed && !v->threadvar && !v->absolute && v->external_name.empty()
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
        if (p.pass == Pass::Value && p.type->managed) guard(r->scope->local(p.name));
    }
    return out;
}

String Compiler::emit_routine(Routine* r) {
    if (!r->body) {
        if (r->external || r->abstract || (r->owner && (!r->owner->objc_name.empty() || r->owner->kind == Kind::Interface))) return {};
        error(*r->at, "missing body of '" + r->name + "'");
    }
    String out;
    if (r->at->file) out += "\n#line " + std::to_string(r->at->line) + " " + quoted(*r->at->file) + "\n";
    out += signature(r);
    out += "{\n";
    String cell = r->cpp + "_result";
    if (r->result != b.nothing) out += r->result->cpp + " " + cell + "{};\n";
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
    out += local_cleanup(r);
    if (!r->children.empty()) {
        // Bind children first to discover their captures. One stack frame
        // per invocation shares references across all sibling methods.
        String methods;
        for (auto* child : r->children) methods += emit_routine(child);
        out += "struct " + r->cpp + "_frame{\n";
        String init;
        if (r->needs_parent) {
            out += r->parent->cpp + "_frame& ps_parent;\n";
            init = "*this";
        }
        for (auto* s : r->captures) {
            // A record's Pascal Self is (*ps_self); capture the parameter
            // itself. decltype also preserves const and reference parameters.
            String name = s->scope->owner && s->name == "self" ? "ps_self" : s->cpp;
            out += "decltype(" + name + ")& " + name + ";\n";
            if (!init.empty()) init += ",";
            init += name;
        }
        out += methods + "} " + r->cpp + "_env{" + init + "};\n";
    }
    Parser p(*this, r->scope, r->body);
    p.binding_limit = r->binding_limit;
    out += p.routine_body();
    if (!p.done()) p.fail("unexpected input in routine body");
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
    return out + "\n";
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

// Group small units so the cost of parsing the shared declarations stays
// bounded on large projects. Keep whole units together and use declaration
// counts that exclude private helpers, so adding one cannot move units.
static usize assign_groups(const Vec<Module*>& order, const Vec<Routine*>& functions) {
    UnorderedMap<Module*, usize> sizes;
    usize total = 0;
    for (auto* r : functions) {
        Module* m = r->scope ? r->scope->module : nullptr;
        if (!m || m->builtin || m->program || !r->body || r->implementation_only) continue;
        ++sizes[m];
        ++total;
    }
    Vec<Module*> units;
    for (auto* m : order) {
        if (m->builtin || m->program) continue;
        if (m->initialization || m->finalization) ++sizes[m];
        if (sizes[m]) units.push_back(m);
    }
    if (units.empty()) return 1;
    usize count = min(units.size(), max(usize{4}, (total + 511) / 512));
    Vec<usize> load(count);
    std::stable_sort(units.begin(), units.end(), [&](Module* a, Module* b) { return sizes[a] > sizes[b]; });
    for (auto* m : units) {
        auto* lightest = std::min_element(load.data(), load.data() + count);
        m->group = 1 + usize(lightest - load.data());
        *lightest += sizes[m];
    }
    return count + 1;
}

String Translation::source(usize group) const {
    const String& storage = group ? imports : definitions;
    String out;
    out.reserve(64 + header.size() + declarations[group].size() + storage.size() + bodies[group].size());
    if (bodies.size() > 1)
        out += group ? "#define PS_IMPORT_RUNTIME 1\n" : "#define PS_IMPORT_RUNTIME 0\n";
    out += header;
    out += declarations[group];
    out += storage;
    out += bodies[group];
    return out;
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
    Translation result;
    result.bodies.resize(separate ? assign_groups(order, functions) : 1);
    result.declarations.resize(result.bodies.size());
    String declarations, globals;
    UnorderedMap<Module*, String> private_imports;
    for (auto* m : order) {
        String* imports = result.bodies.size() > 1 ? &result.imports : nullptr;
        globals += emit_scope(m->exports, true, imports);
        globals += emit_scope(m->impl, true, imports ? &private_imports[m] : nullptr);
    }
    // Keep an inline routine available at its call sites without adding
    // every inline implementation to every object's dependency key.
    struct InlineBody {
        String text;
        Vec<Routine*> calls;
    };
    UnorderedMap<Routine*, InlineBody> inlines;
    Vec<Vec<Routine*>> uses(result.bodies.size());
    // Each body has an independent scope and a known end. Resume there
    // after a diagnostic instead of guessing how to resynchronize tokens.
    for (auto* r : functions) {
        temporary = 0;
        Module* m = r->scope ? r->scope->module : nullptr;
        usize group = m ? m->group : 0;
        active_module = m;
        inline_uses = &uses[group];
        try {
            if (uses.size() > 1 && r->local_prototype() && !r->share_body()) uses[group].push_back(r);
            if (uses.size() > 1 && r->share_body()) {
                auto& body = inlines[r];
                uses[group].push_back(r);
                inline_uses = &body.calls;
                body.text = emit_routine(r);
            } else result.bodies[group] += emit_routine(r);
        }
        catch (const Error&) { continue; }
    }
    String startup;
    for (auto* m : order) {
        auto block = [&](Range range, const String& name) {
            active_module = m;
            temporary = 0;
            inline_uses = &uses[m->group];
            if (m->group) declarations += "void " + name + "();\n";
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
        if (!cleanup.empty()) {
            if (!finish.empty()) cleanup = finish + "();\n" + cleanup;
            finish = m->prefix + "_clear";
            result.bodies[0] += "static void " + finish + "(){\n" + cleanup + "}\n";
        }
        if (!finish.empty()) finish = "ps_finish[ps_count++] = &" + finish + ";\n";
        if (m->program) startup += finish;
        if (m->initialization) {
            block(m->initialization, m->prefix + "_init");
            startup += m->prefix + "_init();\n";
        }
        if (!m->program) startup += finish;
    }
    if (diag_errors()) diag_finish();
    active_module = nullptr;
    inline_uses = &uses[0];
    result.definitions = emit_vtables();
    inline_uses = nullptr;
    if (uses.size() > 1) for (usize i = 0; i < uses.size(); ++i) {
        // An imported body can itself contain inline calls, including
        // recursive ones. It can also refer to a non-inline private helper:
        // include that prototype without importing the helper's body.
        UnorderedSet<Routine*> seen;
        String prototypes;
        auto& pending = uses[i];
        for (usize k = 0; k < pending.size(); ++k) {
            auto* r = pending[k];
            if (!seen.insert(r).second) continue;
            if (r->local_prototype()) prototypes += signature(r, false) + ";\n";
            if (!r->share_body()) continue;
            const auto& body = inlines.at(r);
            result.bodies[i] += body.text;
            pending.insert(pending.end(), body.calls.begin(), body.calls.end());
        }
        if (!prototypes.empty()) result.bodies[i].insert(0, prototypes);
    }
    if (heap_stats) result.header += "#define PS_TRACK_HEAP 1\n";
    result.header += runtime();
    if (units.contains("fpwritejpeg")) result.header +=
#include "pascal/rtl/images.inc"
    ;
    // A native group needs the public interface and the private declarations
    // of its own units. Imported inline bodies add their defining units to
    // that set, including dependencies discovered through recursive inlines.
    // The metadata/storage owner deliberately retains every type.
    UnorderedSet<Type*> public_types;
    auto add_type = [&](auto& self, UnorderedSet<Type*>& set, Type* t) -> void {
        if (!t || !set.insert(t).second) return;
        self(self, set, t->base);
        self(self, set, t->index);
        self(self, set, t->meta);
        self(self, set, t->result);
        for (auto* f : t->fields) self(self, set, f->type);
        for (auto* i : t->interfaces) self(self, set, i);
        for (auto& p : t->params) self(self, set, p.type);
        for (auto* r : t->methods) {
            self(self, set, r->result);
            for (auto& p : r->params) self(self, set, p.type);
        }
    };
    auto add_scope = [&](Scope* scope) {
        for (auto& [name, s] : scope->names) {
            add_type(add_type, public_types, s->type);
            for (auto* sym = s; sym; sym = sym->overload) if (auto* r = sym->routine) {
                add_type(add_type, public_types, r->result);
                for (auto& p : r->params) add_type(add_type, public_types, p.type);
            }
        }
    };
    add_scope(&system);
    for (auto* m : order) add_scope(m->exports);
    // Format the common closure once. Native groups extend it with private
    // declarations instead of repeating work proportional to the public API.
    result.header += "\n#line 1 \"<Pascal declarations>\"\n" + emit_types(&public_types);
    for (usize i = 0; i < result.bodies.size(); ++i) {
        UnorderedSet<Module*> private_units;
        for (auto* m : order) if (!i || m->group == i) private_units.insert(m);
        for (auto* r : uses[i])
            if (r->scope && r->scope->module) private_units.insert(r->scope->module);
        UnorderedSet<Type*> selected = public_types;
        for (auto* m : private_units)
            for (auto* t : m->type_uses) add_type(add_type, selected, t);
        for (auto& t : types)
            if (!t->module || private_units.contains(t->module)) add_type(add_type, selected, t.get());
        String& header = result.declarations[i];
        header = "\n#line 1 \"<Pascal declarations>\"\n" + emit_types(&selected, &public_types);
        for (auto* r : functions) {
            if (r->owner && (!r->owner->objc_name.empty() || r->owner->kind == Kind::Interface)) continue;
            if (result.bodies.size() > 1 && r->local_prototype()) continue;
            // External declarations have no body scope. Use the symbol's
            // declaring unit for both private imports and exported routines.
            Module* m = r->sym ? r->sym->scope->module : nullptr;
            bool visible_routine = r->owner ? selected.contains(r->owner)
                : r->sym && m && r->sym->scope == m->exports;
            if (m && !private_units.contains(m) && !visible_routine) continue;
            if (r->external) {
                if (r->cpp.starts_with("ps_") && (r->owner == b.object || !r->sym->scope->module ||
                                                  r->sym->scope->module->builtin)) continue;
                validate_external(r->at, r->cpp);
                header += "extern \"C\" ";
            }
            header += signature(r, false) + ";\n";
        }
        header += declarations;
        if (i) for (auto* m : order)
            if (private_units.contains(m)) header += private_imports[m];
    }
    result.definitions += globals;
    if (!scanner.resources.empty() || units.contains("classes"))
        result.definitions += emit_resources(scanner.resources);
    String& out = result.bodies[0];
    out += "\n#line 1 \"<Pascal startup>\"\nint main(int argc,char** argv){\nps_argc=argc;ps_argv=argv;\n";
    out += "void (*ps_finish[" + std::to_string(order.size()) + "])();int ps_count=0;\n";
    out += "try { try {\n" + startup + "} catch (...) { while(ps_count)ps_finish[--ps_count](); throw; }\n";
    out += "while(ps_count)ps_finish[--ps_count]();\n} catch (PsException& ex) {\n";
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
    return result;
}

} // namespace Ftl::Pascal
