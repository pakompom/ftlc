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
    else if (r->share_body() || r->late) prefix += "inline ";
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

String Compiler::import_scope(Scope* s, const Mentions& used) {
    String out;
    for (auto* v : s->vars) {
        if ((v->role == Role::Const && !v->typed_const) || v->absolute) continue;
        if (!v->external_name.empty()) {
            validate_external(v->at, v->external_name);
            out += "extern \"C\" " + v->type->cpp + " " + v->cpp + ";\n";
        } else if (used.contains(v->cpp))
            out += String("extern ") + (v->threadvar ? "thread_local " : "") + v->type->cpp + " " + v->cpp + ";\n";
    }
    return out;
}

String Compiler::emit_scope(Scope* s, bool global) {
    String out;
    for (auto* v : s->vars) {
        if (v->role == Role::Const && !v->typed_const) continue;
        if (!v->external_name.empty()) {
            validate_external(v->at, v->external_name);
            out += "extern \"C\" " + v->type->cpp + " " + v->cpp + ";\n";
            continue;
        }
        if (v->absolute) continue;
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

bool owns_storage(const Symbol* v) {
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
    String prefix;
    if (r->at->file) prefix += "\n#line " + std::to_string(r->at->line) + " " + quoted(*r->at->file) + "\n";
    return prefix + signature(r) + "{\n" + out + "\n";
}

// The root object owns all compiled resources, even those declared by
// units. Keep the payload out of other objects' shared header and cache key.
String Compiler::emit_resources() {
    auto& entries = scanner.resources;
    if (entries.empty() && !units.contains("classes")) return {};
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

void Compiler::emit_startup(String& out, const String& run) {
    out += "\n#line 1 \"<Pascal startup>\"\nint main(int argc,char** argv){\nps_argc=argc;ps_argv=argv;\n";
    out += "void (*ps_finish[" + std::to_string(order.size()) + "])();int ps_count=0;\n";
    out += "try { try {\n" + run + "} catch (...) { while(ps_count)ps_finish[--ps_count](); throw; }\n";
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
}

} // namespace Ftl::Pascal
