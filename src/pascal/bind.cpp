// MIT License, see LICENSE
#include "pascal/model.h"
#include "support/diag.h"

namespace Ftl::Pascal {

String display_type(const Type* t) {
    if (!t) return "untyped";
    if (!t->name.empty()) {
        if (t->at && t->at->text() == t->name) return t->at->spelling();
        return t->name;
    }
    switch (t->kind) {
    case Kind::Pointer: return "^" + display_type(t->base);
    case Kind::ClassRef: return "class of " + display_type(t->base);
    case Kind::Array:
        return "array[" + std::to_string(t->low) + ".." + std::to_string(t->high) + "] of " + display_type(t->base);
    case Kind::Dynamic: case Kind::Open: return "array of " + display_type(t->base);
    case Kind::Set: return t->base ? "set of " + display_type(t->base) : "set";
    case Kind::ShortString: return "string[" + std::to_string(t->high) + "]";
    case Kind::Record: return "record";
    case Kind::Proc: return t->result && t->result->kind != Kind::Void ? "function" : "procedure";
    case Kind::Int: return "integer";
    case Kind::Enum: return "enumeration";
    case Kind::Void: return "procedure";
    case Kind::Nil: return "nil";
    default: return "untyped";
    }
}

[[noreturn]] void Scope::unknown(At id, Type* receiver, bool qualified) const {
    Suggester suggest(id->text().data(), id->text().size());
    auto consider = [&](const Scope* s) {
        if (!s) return;
        for (auto& [name, sym] : s->names)
            if (sym->role != Role::Result) suggest.consider(name.data(), name.size());
    };
    if (receiver) {
        for (auto* t = receiver; t; t = t->base) {
            consider(t->members);
            if (t->kind != Kind::Class && t->kind != Kind::ClassRef && t->kind != Kind::Interface) break;
        }
    } else {
        for (auto* s = this; s; s = s->parent) {
            consider(s);
            if (qualified) break;
            if (s->owner) consider(s->owner->members);
            for (auto* unit : s->uses) consider(unit->exports);
        }
    }
    String message = receiver ? "unknown member '" + id->spelling() + "' of '" + display_type(receiver) + "'"
                              : "unknown identifier '" + id->spelling() + "'";
    if (suggest.unique()) {
        Symbol* sym = receiver ? member(receiver, suggest.best()) :
                      qualified ? this->qualified(suggest.best()) : lookup(suggest.best());
        if (sym) {
            String name = sym->at && sym->at->text() == sym->name ? sym->at->spelling() : sym->name;
            error(*id, message, sym->at, "'" + name + "' declared here", "did you mean '" + name + "'?");
        }
    }
    error(*id, message);
}

String quoted(StringView s) {
    String result = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') result += '\\', result += char(c);
        else if (c >= 32 && c < 127) result += char(c);
        else {
            result += '\\';
            result += char('0' + (c >> 6));
            result += char('0' + (c >> 3 & 7));
            result += char('0' + (c & 7));
        }
    }
    return result + "\"";
}

Symbol* Scope::local(const String& name) const {
    auto it = names.find(name);
    return it == names.end() ? nullptr : it->second;
}

// The compiler's module table includes transitive dependencies and units
// imported by unrelated modules. Only a direct uses clause grants access.
Scope* Scope::unit(const String& name) const {
    for (auto* s = this; s && s->module; s = s->parent) {
        Module* m = s->module;
        if (!m->program && s == m->impl && m->name == name) return m->impl;
        if (!m->program && s == m->exports && m->name == name) return m->exports;
        for (auto* u : s->uses)
            if (u->name == name) return u->exports;
    }
    return nullptr;
}

Symbol* Scope::qualified(const String& name) const {
    if (auto* s = local(name)) return s;
    if (module && this == module->impl) return module->exports->local(name);
    return nullptr;
}

void Scope::require_access(Symbol* sym, At at, Type* accessor) const {
    if (!sym->strict_private) return;
    auto* declaring = sym->scope->owner;
    if (accessor) {
        if (declaring == accessor) return;
    } else {
        for (auto* s = this; s; s = s->parent)
            if (s->owner == declaring) return;
    }
    error(*at, "cannot access strict private member '" + sym->name + "'");
}

Symbol* Scope::lookup(const String& name) const {
    for (auto* s = this; s; s = s->parent) {
        if (auto* sym = s->local(name)) return sym;
        if (s->owner)
            if (auto* sym = s->owner->member(name)) return sym;
        // A unit's own interface wins over implementation imports.
        if (s->module && s == s->module->impl && s->parent)
            if (auto* sym = s->parent->local(name)) return sym;
        for (usize i = s->uses.size(); i > 0; --i)
            if (auto* sym = s->uses[i - 1]->exports->local(name)) return sym;
    }
    return nullptr;
}

Symbol* Type::member(const String& name) const {
    for (auto* t = this; t; t = t->base) {
        if (t->members)
            if (auto* sym = t->members->local(name)) return sym;
        if (t->kind != Kind::Class && t->kind != Kind::ClassRef && t->kind != Kind::Interface && t->kind != Kind::Helper) break;
    }
    return nullptr;
}

// A helper extends lookup in the scopes where it is visible. Only the
// nearest applicable helper participates, even if another defines the name.
Symbol* Scope::member(Type* receiver, const String& name) const {
    if (receiver->has_helpers) {
        auto active = [&](const Scope* s) -> Type* {
            for (usize i = s->helpers.size(); i; --i)
                if (s->helpers[i-1]->base == receiver) return s->helpers[i-1];
            return nullptr;
        };
        for (auto* s = this; s; s = s->parent) {
            if (Type* t = active(s)) return t->member(name);
            if (s->module && s == s->module->impl)
                if (Type* t = active(s->module->exports)) return t->member(name);
            for (usize i = s->uses.size(); i; --i)
                if (Type* t = active(s->uses[i-1]->exports)) return t->member(name);
        }
    }
    return receiver->member(name);
}

At Compiler::synthetic(String name) {
    Token* id = new Token;
    synthetics.emplace_back(id);
    id->word = scanner.identifier(name);
    id->kind = TK::Id;
    static const String system_file = "<System>";
    id->file = &system_file;
    id->line = id->column = 1;
    return id;
}

Scope* Compiler::scope(Scope* parent, Module* m) {
    Scope* s = new Scope;
    scopes.emplace_back(s);
    s->parent = parent;
    s->module = m ? m : parent ? parent->module : nullptr;
    if (parent) s->routine = parent->routine;
    return s;
}

Symbol* Compiler::define(Scope* s, At at, Role role, Type* t, String as) {
    if (!at) at = synthetic(as);
    String name = as.empty() ? at->text() : fold(as);
    Symbol* prev = s->local(name);
    if (prev && (role != Role::Routine || prev->role != Role::Routine))
        error(*at, "duplicate identifier '" + at->spelling() + "'", prev->at, "previous declaration here");
    Symbol* sym = new Symbol;
    symbols.emplace_back(sym);
    sym->at = at;
    sym->name = name;
    // Body edits must not rename subsequent globals or unrelated routines.
    // Nested procedures can refer to their parent's local storage.
    // declare() supplies the routine's actual name. A discarded name here
    // would still renumber every subsequent global in a separate build.
    if (!split_units || role != Role::Routine) {
        if (s->routine && role != Role::Field)
            sym->cpp = s->routine->cpp + "_v" + std::to_string(++s->routine->locals);
        else sym->cpp = fresh(role == Role::Field ? "f" : "v");
    }
    sym->role = role;
    sym->type = t;
    sym->scope = s;
    sym->strict_private = s->strict_private;
    sym->overload = prev;
    s->names[name] = sym;
    if (role == Role::Var || role == Role::Const) s->vars.push_back(sym);
    return sym;
}

Type* Compiler::type(Kind k, At at, String cpp) {
    Type* t = new Type;
    types.emplace_back(t);
    t->kind = k;
    t->at = at;
    if (at) t->name = at->text();
    t->tag = "PsT" + std::to_string(types.size());
    t->cpp = std::move(cpp);
    if (t->cpp.empty()) {
        if (k == Kind::Class) t->cpp = t->tag + "*";
        else if (k == Kind::Interface) t->cpp = "PsInterface";
        else if (k == Kind::ClassRef) t->cpp = "PsVmt*";
        else t->cpp = t->tag;
    }
    if (k == Kind::Class || k == Kind::ClassRef || k == Kind::Interface || k == Kind::Proc ||
        k == Kind::String || k == Kind::Pointer || k == Kind::Nil) t->bytes = 8;
    return t;
}

// Array and pointer spellings depend on the referenced type, which can
// change as forward references are resolved at the end of a type section.
void Type::refresh_cpp() {
    if (kind == Kind::Pointer) cpp = base->cpp + "*";
    else if (array()) {
        cpp = kind == Kind::Array ? "PsArray<" : kind == Kind::Open ? "PsOpen<" : "PsDyn<";
        cpp += base->cpp;
        if (kind == Kind::Array) cpp += "," + std::to_string(u64(high) - u64(low) + 1);
        cpp += ">";
    }
}

Type* Compiler::pointer(Type* base) {
    if (base == b.untyped && b.ptr) return b.ptr;
    Type* t = type(Kind::Pointer);
    t->base = base;
    t->refresh_cpp();
    return t;
}

Type* Compiler::meta(Type* base) {
    if (!base->meta) {
        base->meta = type(Kind::ClassRef);
        base->meta->base = base;
    }
    return base->meta;
}

Type* Compiler::integer(int bytes, bool uns) {
    switch (bytes) {
        case 1: return uns ? b.u8 : b.i8;
        case 2: return uns ? b.u16 : b.i16;
        case 4: return uns ? b.u32 : b.i32;
        default: return uns ? b.u64 : b.i64;
    }
}

Type* Compiler::array(Kind k, Type* base, i64 lo, i64 hi) {
    Type* t = type(k);
    t->low = lo;
    t->high = hi;
    t->base = base;
    t->refresh_cpp();
    t->bytes = k == Kind::Array ? 0 : k == Kind::Open ? 16 : 8;
    return t;
}

Type* Compiler::set_type(Type* base, i64 lo, i64 hi, At at) {
    if (lo < 0 || hi > 255 || hi < lo) error(*at, "set elements must be in 0..255");
    // Fixed sets start at bit zero. PACKSET n rounds each end out to an
    // n-byte boundary, preserving the declared range for source layout.
    i64 first = 0;
    int bytes = hi < 32 ? 4 : 32;
    if (int pack = at->mode.pack_set) {
        first = lo & ~i64(pack * 8 - 1);
        bytes = pack * int((hi - first) / (pack * 8) + 1);
        if (bytes == 3) bytes = 4;
    }
    Type* t = type(Kind::Set, at, "PsSet<" + std::to_string(first) + "," + std::to_string(bytes) + ">");
    t->base = base;
    t->bytes = bytes;
    t->low = lo;
    t->high = hi;
    return t;
}

Routine* Compiler::routine(At at) {
    Routine* r = new Routine;
    routines.emplace_back(r);
    r->at = at;
    if (at) r->name = at->text();
    if (!split_units) r->cpp = "ps_fn" + std::to_string(routines.size());
    r->result = b.nothing;
    return r;
}

bool matching(const Vec<Param>& a, const Vec<Param>& b) {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i) {
        if (!same_storage(a[i].type, b[i].type)) return false;
        if (a[i].pass != b[i].pass) return false;
    }
    return true;
}

static bool same_default(const Expr& a, const Expr& b) {
    if (a.constant && b.constant) return a.value == b.value;
    if (a.numeric_address && b.numeric_address) return a.value == b.value;
    if (a.real && b.real) return x87_cmp(*a.real, *b.real) == 0;
    if (a.literal && b.literal && a.type->str() && b.type->str()) return a.text == b.text;
    if (a.type->kind == Kind::Set && b.type->kind == Kind::Set && !a.text.empty() && !b.text.empty())
        return a.text == b.text;
    return a.code == b.code;
}

// A private routine can be called from an inline body copied to another
// unit. Inserting a different helper must not rename that call target.
static String private_routine_name(Module* m, const Symbol* sym) {
    String name = m->prefix + "p";
    for (u8 c : sym->name) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) name += char(c);
        else {
            constexpr auto digits = "0123456789abcdef";
            name += '_';
            name += digits[c >> 4];
            name += digits[c & 15];
        }
    }
    unsigned index = 0;
    for (auto* p = sym->overload; p; p = p->overload) ++index;
    return name + "_o" + std::to_string(index);
}

Routine* Compiler::declare(Scope* s, Routine* r, bool header) {
    Scope* dest = r->owner ? r->owner->members : s;
    Symbol* old = dest->local(r->name);
    if (old && old->composed) error(*r->at, "duplicate composed member '" + r->name + "'");
    if (!old && !r->owner && s->module && s == s->module->impl) old = s->module->exports->local(r->name);
    Routine* prior = nullptr;
    if (!header || r->external) {
        for (auto* x = old; x && x->role == Role::Routine; x = x->overload) {
            if (x->routine->body) continue;
            if (matching(r->params, x->routine->params) || (r->params.empty() && !x->overload && !r->external)) {
                prior = x->routine;
                break;
            }
        }
    }
    if (prior) {
        if (!r->params.empty()) {
            for (usize i = 0; i < r->params.size(); ++i) {
                const DefaultArgument* declared = prior->params[i].def;
                const DefaultArgument* repeated = r->params[i].def;
                if (repeated && (!declared || !same_default(repeated->source, declared->source)))
                    error(*r->params[i].at, "default value differs from previous declaration",
                          prior->params[i].at, "previous parameter declaration");
                r->params[i].def = declared;
            }
            prior->params = r->params;
        }
        if (r->result != b.nothing && !same_storage(r->result, prior->result))
            error(*r->at, "function result differs from declaration of '" + r->name + "'");
        if (r->no_return && !prior->no_return)
            error(*r->at, "noreturn missing from previous declaration", prior->at, "previous declaration");
        prior->inline_hint |= r->inline_hint;
        prior->no_inline |= r->no_inline;
        prior->at = r->at;
        if (r->convention != Convention::Default) {
            if (procedure_abi(r->convention) != procedure_abi(prior->convention))
                error(*r->at, "calling convention differs from declaration of '" + r->name + "'");
            prior->convention = r->convention;
        }
        prior->forward = false;
        if (r->external) {
            prior->external = true;
            prior->library = r->library;
            prior->external_name = r->external_name;
        }
        r = prior;
    } else {
        if (r->owner && !header) error(*r->at, "no matching declaration for method '" + r->name + "'");
        if (old && old->role == Role::Routine)
            for (auto* x = old; x; x = x->overload)
                if (matching(r->params, x->routine->params)) error(*r->at, "duplicate routine '" + r->name + "'");
        r->sym = define(dest, r->at, Role::Routine, r->result, r->name);
        r->sym->routine = r;
        // Allocate once, at the first declaration. A forward's implementation
        // and a nested routine must not consume top-level names.
        if (split_units && s->module) {
            Module* m = s->module;
            r->implementation_only = !r->owner && !r->nested && s == m->impl && !m->program && !m->builtin;
            if (r->nested) r->cpp = s->routine->cpp + "_n" + std::to_string(s->routine->children.size());
            else if (r->implementation_only) r->cpp = private_routine_name(m, r->sym);
            else r->cpp = m->prefix + "f" + std::to_string(++m->routine_count);
        }
        if (r->owner) r->owner->methods.push_back(r);
        if (r->nested) s->routine->children.push_back(r);
        else functions.push_back(r);
    }
    if (r->external) {
        if (r->external_name.empty()) r->external_name = r->at->spelling();
        r->cpp = r->external_name;
    }
    r->sym->cpp = r->cpp;
    if (header) return r;

    Scope* body = r->scope = scope(s);
    body->routine = r;
    body->owner = r->owner;
    for (auto& p : r->params) {
        auto* param = define(body, p.at, Role::Var, p.type, p.name);
        param->readonly = p.pass == Pass::Const || p.pass == Pass::ConstRef;
        body->vars.pop_back(); // storage belongs to the parameter
        if (p.type == b.untyped) param->value = Expr(b.untyped, "(*(unsigned char*)" + param->cpp + ")", true);
    }
    if (r->result != b.nothing) {
        auto* result = define(body, r->at, Role::Result, r->result, "result");
        result->cpp = r->cpp + "_result";
    }
    if (r->owner && !r->is_static) {
        bool record = r->owner->record_receiver();
        Type* receiver = r->owner->kind == Kind::Helper ? r->owner->base : r->owner;
        auto* self = define(body, r->at, Role::Var, r->class_method ? meta(receiver) : receiver, "self");
        body->vars.pop_back();
        self->cpp = record ? "(*ps_self)" : "ps_self";
    }
    return r;
}

void Compiler::setup() {
    b.nothing = type(Kind::Void, nullptr, "void");
    b.untyped = type(Kind::Untyped, nullptr, "void");
    b.nil = type(Kind::Nil, nullptr, "decltype(nullptr)");
    auto scalar = [&](Kind k, const char* cpp, int bytes, bool uns = false) {
        Type* t = type(k, nullptr, cpp);
        t->bytes = bytes;
        t->uns = uns;
        if (t->ordinal()) {
            u64 mask = ~u64(0) >> (64 - bytes * 8);
            t->high = i64(uns ? mask : mask >> 1);
            t->low = uns ? 0 : -t->high - 1;
        }
        return t;
    };
    b.i8 = scalar(Kind::Int, "int8_t", 1);
    b.u8 = scalar(Kind::Int, "uint8_t", 1, true);
    b.i16 = scalar(Kind::Int, "int16_t", 2);
    b.u16 = scalar(Kind::Int, "uint16_t", 2, true);
    b.i32 = scalar(Kind::Int, "int32_t", 4);
    b.u32 = scalar(Kind::Int, "uint32_t", 4, true);
    b.i64 = scalar(Kind::Int, "int64_t", 8);
    b.u64 = scalar(Kind::Int, "uint64_t", 8, true);
    b.boolean = scalar(Kind::Bool, "bool", 1, true);
    b.boolean->high = 1;
    b.ch = scalar(Kind::Char, "char", 1, true);
    b.wch = scalar(Kind::Char, "char16_t", 2, true);
    b.wch->wide = true;
    b.single = scalar(Kind::Float, "float", 4);
    b.dbl = scalar(Kind::Float, "double", 8);
    b.extended = scalar(Kind::Float, "double", 8);
    b.extended->extended = true;
    b.str = type(Kind::String, nullptr, "PsStr");
    b.str->base = b.ch;
    b.wide = type(Kind::String, nullptr, "PsWide");
    b.wide->base = b.wch;
    b.wide->wide = true;
    b.ptr = pointer(b.untyped);
    b.pchar = pointer(b.ch);
    b.pwide = pointer(b.wch);
    b.vararg = scalar(Kind::Opaque, "PsVarArg", 32);
    b.set = set_type(b.u8, 0, 255, synthetic("set"));
    auto bind = [&](Type* t, InitList<const char*> aliases) {
        for (auto* name : aliases) {
            if (t->name.empty()) t->name = name;
            define(&system, nullptr, Role::Type, t, name);
        }
    };
    bind(b.i8, {"shortint","int8"});
    bind(b.u8, {"byte","uint8"});
    bind(b.i16, {"smallint","int16"});
    bind(b.u16, {"word","uint16","tsystemcodepage"});
    bind(b.i32, {"integer","longint","int32","hresult"});
    bind(b.u32, {"cardinal","dword","longword","uint32"});
    bind(b.i64, {"int64","nativeint","ptrint","sizeint","intptr"});
    bind(b.u64, {"qword","uint64","nativeuint","ptruint","sizeuint","uintptr","tthreadid"});
    bind(b.boolean, {"boolean"});
    bind(scalar(Kind::Bool,"uint8_t",1,true), {"bytebool"});
    bind(scalar(Kind::Bool,"uint16_t",2,true), {"wordbool"});
    bind(scalar(Kind::Bool,"int32_t",4), {"longbool"});
    bind(b.ch, {"char","ansichar"});
    bind(b.wch, {"widechar","unicodechar"});
    bind(b.single, {"single"});
    bind(b.dbl, {"double","real","valreal","tdatetime","tdate","ttime"});
    bind(b.extended, {"extended","cextended"});
    bind(b.str, {"string","ansistring","utf8string","rawbytestring"});
    bind(b.wide, {"widestring","unicodestring"});
    auto* shortstr = scalar(Kind::ShortString, "PsShort<255>", 256);
    shortstr->base = b.ch;
    shortstr->high = 255;
    bind(shortstr, {"shortstring"});
    bind(b.ptr, {"pointer","codepointer"});
    bind(b.pchar, {"pchar","pansichar","putf8char"});
    bind(b.pwide, {"pwidechar","punicodechar"});
    bind(b.vararg, {"tvarrec"});
    bind(scalar(Kind::Opaque,"PsCritical",8), {"trtlcriticalsection"});
    Type* file = scalar(Kind::Opaque,"PsFile",24);
    bind(file, {"text","textfile"});
    bind(scalar(Kind::Opaque,"PsBinaryFile",16), {"file"});
    for (auto* name : {"byte","shortint","smallint","word","longint","cardinal","integer","longword","dword",
                       "int64","qword","single","double","extended","boolean","longbool","pointer","string",
                       "ansistring","widestring","unicodestring","shortstring","ptrint","ptruint","sizeint","sizeuint",
                       "int8","int16","int32","uint8","uint16","uint32","uint64","trtlcriticalsection"})
        bind(pointer(system.local(name)->type), {("p" + String(name)).c_str()});
    auto var = [&](const char* name, Type* t, const char* cpp) {
        auto* sym = define(&system, nullptr, Role::Var, t, name);
        sym->cpp = cpp;
    };
    var("randseed", b.u32, "ps_randseed");
    var("exitcode", b.i32, "ps_exitcode");
    var("filemode", b.u8, "ps_filemode");
    var("defaultsystemcodepage", b.u16, "ps_default_codepage");
    for (auto* name : {"input","stdin"}) var(name, file, "ps_input");
    for (auto* name : {"output","stdout"}) var(name, file, "ps_output");
    for (auto* name : {"erroutput","stderr"}) var(name, file, "ps_erroutput");
    auto number = [&](const char* name, Type* t, i64 n) {
        auto& e = define(&system, nullptr, Role::Const, t, name)->value;
        e = Expr(t, std::to_string(n));
        e.value = n;
        e.constant = e.literal = e.demand.constant = true;
        if (t == b.ch) e.text += char(n);
    };
    number("maxint", b.i32, 2147483647);
    number("maxlongint", b.i32, 2147483647);
    number("maxword", b.u16, 65535);
    number("cp_utf8", b.u16, 65001);
    number("cp_none", b.u16, 65535);
    number("maxbyte", b.u8, 255);
    number("maxshortint", b.i8, 127);
    number("maxsmallint", b.i16, 32767);
    number("maxcardinal", b.u32, 4294967295);
    number("maxint64", b.i64, 9223372036854775807LL);
    number("maxlongword", b.u32, 4294967295);
    number("directoryseparator", b.ch, '/');
    number("stdinputhandle", b.i32, 0);
    number("stdoutputhandle", b.i32, 1);
    number("stderrorhandle", b.i32, 2);
    number("pathdelim", b.ch, '/');
    number("pathseparator", b.ch, ':');
    auto& nl = define(&system, nullptr, Role::Const, b.str, "lineending")->value;
    nl = Expr(b.str, "PsStr(\"\\n\")");
    nl.literal = true;
    nl.text = "\n";
    auto& pi = define(&system, nullptr, Role::Const, b.extended, "pi")->value;
    pi = Expr(b.extended, "3.14159265358979323846");
    pi.real = real_literal("3.14159265358979323846");
    pi.literal = pi.demand.constant = true;
    setup_objects();
    setup_platform();
}

} // namespace Ftl::Pascal
