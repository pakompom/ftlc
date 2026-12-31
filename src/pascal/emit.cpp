// MIT License, see LICENSE
#include "pascal/groups.h"
#include "support/diag.h"

namespace Ftl::Pascal {

bool Param::cpp_reference() const {
    if (type->kind == Kind::Open || type->kind == Kind::Untyped) return false;
    if (pass == Pass::Const)
        return !type->ordinal() && !type->pointer() && !type->real() && type->kind != Kind::Proc;
    return pass == Pass::Var || pass == Pass::Out || pass == Pass::ConstRef;
}

String param_type(const Param& p) {
    if (p.type->kind == Kind::Untyped)
        return p.pass == Pass::Var || p.pass == Pass::Out ? "void*" : "const void*";
    String cpp = p.type->cpp;
    if (p.cpp_reference()) cpp += p.pass == Pass::Var || p.pass == Pass::Out ? "&" : " const&";
    return cpp;
}

String proc_signature(const Type* t) {
    bool bound = t->of_object || t->nested;
    String args = bound ? "void*" : "";
    for (const Param& p : t->params) {
        if (!args.empty()) args += ",";
        args += param_type(p);
    }
    if (t->reference) return "PsReference<" + t->result->cpp + (args.empty() ? "" : ",") + args + ">";
    String pointer = t->result->cpp + "(*)(" + args + ")";
    return bound ? "PsMethod<" + pointer + ">" : pointer;
}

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

// C++ [[noreturn]] allows exceptions to escape, so it covers routines
// that unconditionally raise. Pascal noreturn forbids unwinding.
bool never_returns(const Routine* r) {
    if (r->no_return) return true;
    if (!r->body) return false;
    const Token& first = r->body.begin[1]; // after begin
    return first.kind == TK::Id && !first.escaped && first.text() == "raise";
}

static void validate_external(At at, const String& name) {
    if (name.empty() || (name.front() >= '0' && name.front() <= '9'))
        error(*at, "invalid native identifier '" + name + "'");
    for (char ch : name)
        if (!(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z') &&
            !(ch >= '0' && ch <= '9') && ch != '_') error(*at, "invalid native identifier '" + name + "'");
}

String Compiler::signature(Routine* r, bool names) {
    String prefix;
    if (!r->external_name.empty()) {
        validate_external(r->at, r->external_name);
        prefix = "extern \"C\" ";
    }
    if (never_returns(r)) prefix += "[[noreturn]] ";
    if (r->no_inline) prefix += "[[gnu::noinline]] ";
    else if (r->share_body() || r->late) prefix += "inline ";
    return prefix + r->result->cpp + " " + r->cpp + parameter_list(r, names);
}

String Compiler::prototype(Routine* r) {
    if (r->owner && (!r->owner->objc_name.empty() || r->owner->kind == Kind::Interface)) return {};
    if (r->external && r->cpp == r->external_name) return {};
    String text = signature(r, false);
    if (!r->external_name.empty() && r->cpp != r->external_name)
        text += " PS_ALIAS(" + r->external_name + ")";
    return text + ";\n";
}

static String storage(const Symbol* v) {
    String out = v->threadvar ? "thread_local " : "";
    return out + v->type->cpp + " " + v->cpp;
}

// Emit explicit initialization and finalization for records with lifetime operators.
static bool scheduled(const Symbol* v) {
    return v->type->custom_lifetime && v->role == Role::Var && !v->boxed && !v->threadvar;
}
static String raw_storage(const Symbol* v) {
    return "PsRaw<" + v->type->cpp + "> " + v->cpp + "_raw; " + v->type->cpp + "& " + v->cpp + " = ";
}

static String global_value(const Symbol* v) {
    if (v->init.empty()) return "{};\n";
    // Captures by reference are not allowed outside a function.
    if (v->init.find("[&]") != String::npos) return " = [](){return " + v->init + ";}();\n";
    return " = " + v->init + ";\n";
}

static String external_variable(const Symbol* v) {
    validate_external(v->at, v->external_name);
    return "extern \"C\" " + storage(v) + " PS_ALIAS(" + v->external_name + ");\n";
}

String Compiler::import_scope(Scope* s, const Mentions& used) {
    String out;
    for (auto* v : s->vars) {
        if ((v->role == Role::Const && !v->typed_const) || v->absolute) continue;
        if (!v->external_name.empty()) {
            out += external_variable(v);
        } else if (used.contains(v->cpp)) out += "extern " + (scheduled(v) ? v->type->cpp + "& " + v->cpp : storage(v)) + ";\n";
    }
    return out;
}

String Compiler::emit_scope(Scope* s, bool global) {
    String out;
    for (auto* v : s->vars) {
        if (v->role == Role::Const && !v->typed_const) continue;
        if (!v->external_name.empty()) {
            out += external_variable(v);
            continue;
        }
        if (v->absolute) continue;
        if (v->boxed) {
            out += v->box_reference() + "\n";
            if (!v->init.empty()) out += v->cpp + "=" + v->init + ";\n";
            continue;
        }
        if (scheduled(v)) {
            out += raw_storage(v) + (global ? v->cpp + "_raw.value;\n" : "*::new((void*)&" + v->cpp + "_raw) " + v->type->cpp + "(" + v->init + ");\n");
            continue;
        }
        if (!global && v->typed_const) out += "static ";
        out += storage(v);
        if (global) out += global_value(v);
        else if (!v->init.empty()) out += "=" + v->init + ";";
        // Pascal leaves ordinary local array elements uninitialized.
        else if (v->type->kind == Kind::Array && !v->type->needs_init) out += ";";
        else out += "{};";
    }
    return out;
}

String Compiler::attribute_list(At decl, const String& symbol, const String& linkage, String& out) const {
    auto it = attributes.find(decl);
    if (it == attributes.end()) return "nullptr";
    String list;
    for (const String& factory : it->second) {
        out += "PsObject* " + factory + "();\n";
        list += "&" + factory + ",";
    }
    out += linkage + "const PsAttributeFactory " + symbol + "[]={" + list + "nullptr};\n";
    return symbol;
}

String Compiler::emit_storage() {
    String out = attribute_factories, rows;
    for (auto* m : order) {
        out += emit_scope(m->exports, true) + emit_scope(m->impl, true);
        if (m->resource_strings.empty()) continue;
        String unit;
        for (const Symbol* v : m->resource_strings)
            unit += "{" + quoted(m->name + "." + v->name) + ",&" + v->cpp + "," + v->init + "},\n";
        if (m->program) rows.insert(0, unit);
        else rows += unit;
    }
    // System traverses the table only when a translation is requested.
    out += "static void* ps_resource_strings(){";
    if (rows.empty()) return out + "return nullptr;}\n";
    return out + "static struct {const char* name; PsStr* value; PsStr original;} items[]={\n"
         + rows + "{}};return items;}\n";
}

// Use a stable unit ID across object files.
String unit_id(const Module* m) { return std::to_string(Words::hash(m->name)) + "ULL"; }

// Emit inline definitions so the linker can merge specializations
// instantiated independently in multiple routine bodies.
String Compiler::emit_late_storage(usize first) {
    String out;
    for (usize i = first; i < late_variables.size(); ++i)
        if (const Symbol* v = late_variables[i]; !v->absolute) out += "inline " + storage(v) + global_value(v);
    return out;
}

String Compiler::emit_late_class_inits() {
    String out;
    for (auto* r : late_class_inits)
        out += "inline PsLateClass " + r->cpp + "_late{&" + r->cpp + "," +
               unit_id(r->scope->module) + "," + (r->destructor ? "true" : "false") + "};\n";
    return out;
}

bool owns_storage(const Symbol* v) {
    return v->type->managed && !v->boxed && !v->threadvar && !v->absolute && v->external_name.empty()
        && (v->role == Role::Var || v->typed_const);
}

String Compiler::start_variable(const Symbol* v) {
    return scheduled(v) && !v->absolute && v->external_name.empty() ? "::new((void*)&" + v->cpp + ") " + v->type->cpp + "(" + v->init + ");\n" : String();
}
String Compiler::finish_variable(const Symbol* v) {
    if (!owns_storage(v)) return {};
    return scheduled(v) ? "ps_end_element(&" + v->cpp + ");\n" : v->cpp + ".ps_clear();\n";
}

static String local_cleanup(Routine* r) {
    // Interface destructors can inspect other locals, so cleanup order matters.
    // Scopes with only strings can rely on C++ destructors.
    FinalizationOrder order;
    for (auto& p : r->params)
        if (p.pass == Pass::Value) order.add(p.type);
    bool ends = false;
    for (auto* v : r->scope->vars)
        if (!v->typed_const && owns_storage(v)) {
            order.add(v->type);
            ends |= scheduled(v);
        }
    if (!order.required() && !ends) return {};
    String out;
    auto guard = [&](Symbol* v) {
        out += (scheduled(v) ? "PsEnd<" : "PsOrderedClear<") + v->type->cpp + "> " + v->cpp + "_clear{" + v->cpp + "};";
    };
    auto& vars = r->scope->vars;
    for (usize i = vars.size(); i; --i) {
        auto* v = vars[i - 1];
        if (!v->typed_const && owns_storage(v)) guard(v);
    }
    for (usize i = r->params.size(); i; --i) {
        auto& p = r->params[i - 1];
        if (p.pass == Pass::Value && p.type->managed && !p.type->custom_lifetime && !r->scope->local(p.name)->boxed) guard(r->scope->local(p.name));
    }
    return out;
}

static bool is_self(Symbol* s) { return s->scope->owner && s->name == "self"; }

// Each invocation shares captured variables with its closures.
String Compiler::boxes(Routine* r) {
    if (r->boxed.empty()) return {};
    String out = "struct " + r->cpp + "_boxed{int ps_refs=1;\n";
    for (auto* s : r->boxed) {
        if (is_self(s)) out += self_type(s->frame()) + " ps_self;\n";
        else if (s->typed_const) out += s->type->cpp + "* " + s->cpp + "_static;\n";
        else out += s->type->cpp + " " + s->cpp + "{};\n";
    }
    return out + "};\nPsBox<" + r->cpp + "_boxed> " + r->cpp + "_box(new " + r->cpp + "_boxed);\n";
}

// Closures access captured variables through boxes. Other nested routines
// use the parent frame.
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

// Generate a local class that retains the enclosing routines' boxes.
Code Compiler::closure(Routine* r, Type* t) {
    Vec<Routine*> owners;
    if (!t->reference && !r->outer.empty())
        error(*r->at, "an anonymous routine that uses enclosing variables needs a function reference type");
    Lines position;
    String text = "\n";
    position.move(text, r->at);
    text += emit_routine(r, position);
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
    String out = "[&]{struct " + name + ":" + base + "{\n" + fields + text;
    if (!t->reference) {
        // Method and nested callbacks pass a receiver or frame even without captures.
        if (!t->plain_code()) args = "void*" + args;
        else if (!args.empty()) args.erase(0, 1);
        out += "static " + r->result->cpp + " plain(" + args + "){" + name +
               " self{};return self." + r->cpp + "(" + names + ");}\n";
        Code fn = cpp::text(out + "};return &" + name + "::plain;}()", Level::Primary);
        if (t->plain_code()) return cpp::cast(t, fn);
        return cpp::make(t, {cpp::cast("PsCode", fn), cpp::name("nullptr")});
    }
    out += "static " + r->result->cpp + " enter(" + base + "* self" + args + "){return ((" + name + "*)self)->" + r->cpp + "(" + names + ");}\n";
    out += "static void destroy(" + base + "* self){delete (" + name + "*)self;}\n";
    return cpp::text(out + "};return " + t->cpp + "(new " + name + "{{&" + name + "::enter,&" + name + "::destroy}" + init + "});}()", Level::Primary);
}

String Compiler::emit_routine(Routine* r, Lines& lines) {
    if (!r->body) {
        if (r->external || r->abstract || (r->owner && (!r->owner->objc_name.empty() || r->owner->kind == Kind::Interface))) return {};
        error(*r->at, "missing body of '" + r->name + "'");
    }
    // A cache check can bind this body before its owning unit emits it.
    // Temporary names are local to each binding, including nested routines.
    r->held.clear();
    // Bind nested routines and the body before allocating captured variables.
    String methods, body;
    Lines end; // after the nested routines
    for (auto* child : r->children) {
        end.move(methods, child->at);
        methods += emit_routine(child, end);
    }
    {
        Parser p(*this, r->scope, r->body);
        p.binding_limit = r->binding_limit;
        body = p.routine_body();
        if (!p.done()) p.fail("unexpected input in routine body");
        lines = p.lines;
    }
    String out = unbox(r);
    if (!r->boxed.empty()) {
        out += boxes(r);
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
    if (auto* result = r->result_var)
        out += result->boxed ? result->box_reference() : r->result->cpp + " " + result->cpp + "{};";
    for (auto& p : r->params) {
        auto name = r->scope->local(p.name)->cpp;
        if (p.type->kind == Kind::Open && p.pass == Pass::Value) {
            out += "auto " + name + "_copy=ps_copy(" + name + ");" + name + "=" + p.type->cpp + "(" + name + "_copy);";
        } else if (p.pass == Pass::Out && p.type->managed && !p.type->custom_lifetime) {
            // Another argument may have assigned to the out parameter after cleanup.
            out += name + ".ps_clear();";
        }
    }
    out += emit_scope(r->scope, false);
    for (auto* s : r->boxed)
        if (s->typed_const) out += r->cpp + "_box->" + s->cpp + "_static=&" + s->cpp + ";\n";
    out += local_cleanup(r);
    if (!r->children.empty()) {
        // Sibling routines share one frame per invocation.
        out += "struct " + r->cpp + "_frame{\n";
        String init;
        auto field = [&](const String& decl, const String& value) {
            out += decl + ";\n";
            if (!init.empty()) init += ",";
            init += value;
        };
        if (r->needs_parent) field(r->parent->cpp + "_frame& ps_parent", "*this");
        for (auto* s : r->captures) {
            // Capture the Self pointer for records. Use decltype to preserve
            // const and reference parameters.
            String name = is_self(s) ? "ps_self" : s->cpp;
            field("decltype(" + name + ")& " + name, name);
        }
        Vec<Routine*> boxes;
        for (auto* child : r->children) for (auto* owner : child->boxes)
            if (!contains(boxes, owner)) boxes.push_back(owner);
        for (auto* owner : boxes) field("PsBox<" + owner->cpp + "_boxed>& " + owner->cpp + "_box", owner->cpp + "_box");
        out += methods + "} " + r->cpp + "_env{" + init + "};\n";
    }
    for (const auto& slot : r->held) out += slot.type + " " + slot.name + "{};";
    String text = signature(r) + "{" + out;
    if (r->at->file) {
        Lines start{r->at->file, u32(r->at->line)};
        start.skip(text);
        start.move(text, r->body.begin);
    }
    text += body;
    // Check for unused variables after binding all nested routines.
    for (auto* v : r->scope->vars)
        if (v->role == Role::Var && !v->referenced && !v->absolute && v->external_name.empty())
            warn_at(Warn::UnusedVariable, *v->at, "unused variable '" + v->at->spelling() + "'");
    // Trap on return because the caller may omit code after a noreturn call.
    if (never_returns(r))
        text += "fprintf(stderr,\"noreturn routine %s returned\\n\"," + quoted(r->at->spelling()) + ");exit(255);}";
    else text += r->result_var ? "return " + r->result_var->cpp + ";}" : "}";
    if (!r->boxed.empty()) text += "}";
    return text;
}

// Emit all resources in the root object to avoid invalidating other cache keys.
String Compiler::emit_resources() {
    auto& entries = resources;
    if (entries.empty())
        return "static uint64_t ps_find_resource(const PsStr&,const PsStr&){return 0;}\n"
               "static void* ps_resource_data(uint64_t,int64_t& size){size=0;return nullptr;}\n";
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a.type != b.type) return a.type < b.type;
        if (a.name != b.name) return a.name < b.name;
        return a.language < b.language;
    });
    String out = "static const struct PsResource { const char *type,*name,*data; int64_t size; } ps_resources[]={\n";
    const Resource* prev = nullptr;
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
static constexpr size_t ps_resource_count = sizeof(ps_resources) / sizeof(ps_resources[0]);
static uint64_t ps_find_resource(const PsStr& type, const PsStr& name) {
    size_t lo = 0, hi = ps_resource_count, handle = 0;
    while (lo < hi) {
        size_t mid = lo + (hi-lo)/2;
        const auto& item = ps_resources[mid];
        int cmp = strcmp(item.type,type.data());
        if (!cmp) cmp = strcmp(item.name,name.data());
        if (!cmp) handle = mid + 1;
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    return handle;
}
static void* ps_resource_data(uint64_t handle, int64_t& size) {
    if (!handle || handle > ps_resource_count) { size = 0; return nullptr; }
    const auto& item = ps_resources[handle - 1];
    size = item.size;
    return (void*)item.data;
}
)pas";
    return out;
}

void Compiler::emit_startup(String& out, const String& run) {
    out += "\n#line 1 \"<Pascal startup>\"\n";
    // Standard TextRecs install file drivers and inspect descriptors at startup.
    // Other objects can reference any of them in a separate build.
    String flush;
    for (const auto& file : standard_files) {
        if (!split_units && !system.local(file.name)->referenced) continue;
        out += "PsFile " + String(file.cpp) + "(" + std::to_string(file.fd) + ");\n";
        if (file.fd) flush += "ps_finish_text(" + String(file.cpp) + ");\n";
    }
    out += "void ps_finish_stdio(){\n" + flush + "}\n";
    out += "void ps_report_exception(const PsException& ex){\n";
    out += "fprintf(stderr,\"Unhandled exception %s\",ex.object->vmt->name);\n";
    if (auto it = units.find("sysutils"); it != units.end()) {
        auto* exc = it->second->exports->local("exception");
        if (exc && exc->type->member("message")) {
            auto* t = exc->type;
            out += "if(ps_is(ex.object," + t->vmt() + ")) fprintf(stderr,\": %s\",((" + t->cpp + ")ex.object)->"
                + t->member("message")->cpp + ".data());\n";
        }
    }
    out += "fprintf(stderr,\"\\n\");}\n";
    out += "int main(int argc,char** argv){\nps_argc=argc;ps_argv=argv;\n";
    out += "static void (*finishers[" + std::to_string(order.size()) + "])();ps_finish=finishers;\n";
    out += "try { try {\n" + run + "} catch (...) { ps_shutdown(); throw; }\n";
    out += "ps_shutdown();\n} catch (PsException& ex) {\n";
    out += "ps_report_exception(ex);return 217; }\nreturn ps_exitcode;\n}\n";
}

} // namespace Ftl::Pascal
