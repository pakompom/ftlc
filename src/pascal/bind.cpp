// MIT License, see LICENSE
#include "pascal/model.h"
#include "support/diag.h"

namespace Ftl::Pascal {

void Symbol::warn_deprecated(At use) const {
    if (!deprecated) return;
    String message = "'" + at->spelling() + "' is deprecated";
    if (deprecated->kind == TK::Text) message += " (" + deprecated->text() + ")";
    warn_at(Warn::Deprecated, *use, message);
}

String display_type(const Type* t) {
    if (!t) return "untyped";
    if (t->instance) {
        String name = t->generic->at->spelling() + "<";
        for (const auto& argument : t->instance->arguments) {
            if (&argument != &t->instance->arguments[0]) name += ", ";
            if (!argument.constant) name += display_type(argument.type);
            else name += argument.value.constant ? std::to_string(argument.value.value) : argument.value.code;
        }
        return name + ">";
    }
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

[[noreturn]] void Scope::unknown(At id, Type* receiver, bool qualified, u32 limit) const {
    if (receiver)
        if (auto* hidden = receiver->member(id->text())) require_access(hidden, id, nullptr, receiver);
    Suggester suggest(id->text().data(), id->text().size());
    auto consider = [&](const Scope* s) {
        if (!s) return;
        for (auto& [name, sym] : s->names)
            if (sym->role != Role::Result && (sym->declared_at <= limit || s->local(name, limit)))
                suggest.consider(name.data(), name.size());
    };
    if (receiver) {
        for (auto* t = receiver; t; t = t->ancestor()) consider(t->members);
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
        Symbol* sym = receiver ? member(receiver, suggest.best(), limit) :
                      qualified ? this->qualified(suggest.best(), limit) : lookup(suggest.best(), limit);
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

Symbol* Scope::local(const String& name, u32 limit) const {
    auto it = names.find(name);
    if (it == names.end()) return nullptr;
    // Overloads are prepended. A deferred body sees exactly the head
    // present when its declarations were complete.
    Symbol* sym = it->second;
    while (sym && sym->declared_at > limit) sym = sym->overload;
    return sym;
}

// Type names overload by the number of generic arguments. A declaration
// with another arity does not hide one from an enclosing scope or unit.
// The type whose declaration directly contains another one. A method body
// sees the types, constants and class variables of all enclosing types.
static Type* enclosing_type(const Type* t) {
    return t->members && t->members->parent ? t->members->parent->owner : nullptr;
}

Symbol* Scope::type(const String& name, usize arity, u32 limit, bool qualified) const {
    Symbol* nearest = nullptr;
    auto visit = [&](Symbol* sym) -> Symbol* {
        if (!sym || sym->role != Role::Type) return nullptr;
        if (!nearest) nearest = sym;
        for (auto* s = sym; s; s = s->overload)
            if ((s->type->kind == Kind::Generic ? s->type->generic->parameters.size() : 0) == arity) return s;
        // Inside a specialization the plain name also stands for the generic.
        return sym->type->instance && sym->type->instance->self == sym &&
               sym->type->instance->arguments.size() == arity ? sym : nullptr;
    };
    for (auto* s = this; s; s = s->parent) {
        if (auto* found = visit(s->local(name, limit))) return found;
        if (!qualified)
            for (Type* t = s->owner; t; t = enclosing_type(t))
                if (auto* found = visit(visible_member(t, name))) return found;
        // The unit's own interface comes before what its implementation uses.
        bool implementation = s->module && s == s->module->impl;
        if (implementation)
            if (auto* found = visit(s->module->exports->local(name, limit))) return found;
        if (qualified) break;
        for (usize i = s->uses.size(); i; --i)
            if (auto* found = visit(s->uses[i - 1]->exports->local(name, limit))) return found;
    }
    return nearest;
}

// The compiler's module table includes transitive dependencies and units
// imported by unrelated modules. Only a direct uses clause grants access.
Scope* Scope::unit(const String& name) const {
    for (auto* s = this; s && s->module; s = s->parent) {
        Module* m = s->module;
        if (!m->program && s == m->impl && m->name == name) return m->impl;
        if (!m->program && s == m->exports && m->name == name) return m->exports;
        for (auto* u : s->uses)
            if (u->name == name || (u->builtin && name.starts_with("system.") && library_name(name) == u->name)) return u->exports;
    }
    return nullptr;
}

Symbol* Scope::qualified(const String& name, u32 limit) const {
    return lookup(name, limit, nullptr, true);
}

bool Scope::accessible(Symbol* sym, Type* receiver, Type* accessor) const {
    Visibility v = sym->visibility;
    if (v == Visibility::Public || v == Visibility::Published) return true;
    Type* declaring = sym->scope->owner;
    if (!declaring) return true;
    Module* here = accessor ? accessor->members->module : module;
    if (v == Visibility::Private) return sym->scope->module == here;
    if (receiver && receiver->kind == Kind::ClassRef) receiver = receiver->base;
    if (!receiver) receiver = declaring;
    // A unit can access protected members inherited by a descendant
    // declared there, even when the caller itself is not a method.
    if (v == Visibility::Protected && (sym->scope->module == here ||
        (receiver->members && receiver->members->module == here && inherits(receiver, declaring)))) return true;
    for (auto* s = this; !accessor && s; s = s->parent) accessor = s->owner;
    for (auto* t = accessor; t; ) {
        if (t == declaring) return true;
        Scope* enclosing = t->members ? t->members->parent : nullptr;
        t = enclosing ? enclosing->owner : nullptr;
    }
    // A child method may use strict protected members via Self or an
    // ancestor-typed expression. A sibling receiver does not qualify.
    return v != Visibility::StrictPrivate && accessor &&
           inherits(accessor, receiver) && inherits(receiver, declaring);
}

void Scope::require_access(Symbol* sym, At at, Type* accessor, Type* receiver) const {
    if (accessible(sym, receiver, accessor)) return;
    const char* level = sym->visibility == Visibility::Private ? "private" :
                        sym->visibility == Visibility::Protected ? "protected" :
                        sym->visibility == Visibility::StrictPrivate ? "strict private" : "strict protected";
    String name = sym->at && sym->at->text() == sym->name ? sym->at->spelling() : sym->name;
    if (sym->routine && !sym->routine->operation.empty()) name = "operator " + sym->routine->operation;
    error(*at, String("cannot access ") + level + " member '" + name + "'",
          sym->at, "member declared here");
}

Symbol* Scope::visible_member(Type* receiver, const String& name) const {
    // Inaccessible declarations do not hide visible ancestors, enclosing
    // variables in a with statement, or a public overload of the same name.
    for (auto* t = receiver; t; t = t->ancestor())
        if (t->members)
            for (auto* s = t->members->local(name); s; s = s->overload)
                if (accessible(s, receiver)) return s;
    return nullptr;
}

Symbol* Scope::lookup(const String& name, u32 limit, Vec<Symbol*>* candidates, bool qualified) const {
    Symbol* first = nullptr;
    // Keep declaration chains local. Linking an implementation's private
    // overloads onto its interface would expose them to every importer.
    auto visit = [&](Symbol* group, bool private_part = false) {
        if (!group) return false;
        if (!first) first = group;
        if (!candidates || !group->routine || group->scope->owner) return true;
        if (group != first) {
            if (candidates->empty())
                for (auto* x = first; x; x = x->overload) candidates->push_back(x);
            for (auto* x = group; x; x = x->overload) {
                bool hidden = false;
                for (auto* nearer : *candidates)
                    if (matching(nearer->routine->params, x->routine->params)) { hidden = true; break; }
                if (!hidden) candidates->push_back(x);
            }
        }
        return !private_part && !group->routine->is_overload;
    };
    const Scope* visited = nullptr;
    for (auto* s = this; s; s = s->parent) {
        const Scope* api = s->module && s == s->module->impl ? s->module->exports : nullptr;
        if (s != visited && visit(s->local(name, limit), api != nullptr)) break;
        if (!qualified && s->owner) {
            if (visit(member(s->owner, name, limit))) break;
            Type* t = enclosing_type(s->owner);
            while (t && !visit(member(t, name, limit))) t = enclosing_type(t);
            if (t) break;
        }
        // The interface and implementation are one declaration group.
        // Search both before imports, then skip the interface's locals.
        if (api) {
            if (visit(api->local(name, limit))) break;
            if (first && !first->routine->is_overload) break;
            visited = api;
        }
        if (qualified) break;
        for (usize i = s->uses.size(); i > 0; --i)
            if (visit(s->uses[i - 1]->exports->local(name, limit))) return first;
    }
    return first;
}

Symbol* Type::member(const String& name) const {
    for (auto* t = this; t; t = t->ancestor())
        if (t->members)
            if (auto* sym = t->members->local(name)) return sym;
    return nullptr;
}

// A helper extends lookup in the scopes where it is visible. Only the
// nearest applicable helper of a type participates, even if another defines
// the name. Helpers of an ancestor class come after the class itself.
Type* Scope::helper(Type* extended, u32 limit) const {
    if (!extended->has_helpers) return nullptr;
    auto active = [&](const Scope* s) -> Type* {
        for (usize i = s->helpers.size(); i; --i) {
            const auto& helper = s->helpers[i - 1];
            if (helper.declared_at <= limit && helper.type->base == extended) return helper.type;
        }
        return nullptr;
    };
    for (auto* s = this; s; s = s->parent) {
        if (Type* t = active(s)) return t;
        if (s->module && s == s->module->impl)
            if (Type* t = active(s->module->exports)) return t;
        for (usize i = s->uses.size(); i; --i)
            if (Type* t = active(s->uses[i-1]->exports)) return t;
    }
    return nullptr;
}

Symbol* Scope::member(Type* receiver, const String& name, u32 limit) const {
    Type* instance = receiver->kind == Kind::ClassRef ? receiver->base : receiver;
    if (instance->completed_at > limit) return nullptr;
    for (auto* t = receiver; t; t = t->ancestor()) {
        for (auto* h = helper(t, limit); h; h = h->parent_helper)
            for (auto* s = h->members->local(name); s; s = s->overload)
                if (accessible(s, h)) return s;
        if (t->members)
            for (auto* s = t->members->local(name); s; s = s->overload)
                if (accessible(s, receiver)) return s;
    }
    return nullptr;
}

At Compiler::synthetic(String name) {
    Token* id = new Token;
    synthetics.emplace_back(id);
    id->word = scanner.words.identifier(name);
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
    // The implementation extends its own interface. Imports remain
    // shadowable, and routine overloads keep separate visibility chains.
    if (!prev && s->module && s == s->module->impl) {
        Symbol* api = s->module->exports->local(name);
        if (api && (role != Role::Routine || api->role != Role::Routine)) prev = api;
    }
    if (!prev && !at->mode.delphi && s->owner && s->routine && s == s->routine->scope) {
        if (auto* member = s->visible_member(s->owner, name))
            error(*at, "duplicate identifier '" + at->spelling() + "'", member->at, "member declared here");
    }
    if (prev && (role != Role::Routine || prev->role != Role::Routine)) {
        Symbol* conflict = prev;
        if (role == Role::Type && prev->role == Role::Type && prev->scope == s) {
            auto arity = [](Type* type) -> usize {
                return type->kind == Kind::Generic ? type->generic->parameters.size() : 0;
            };
            while (conflict && arity(conflict->type) != arity(t)) conflict = conflict->overload;
        }
        if (t->kind == Kind::Generic && t->generic->routine) conflict = nullptr;
        if (conflict)
            error(*at, "duplicate identifier '" + at->spelling() + "'", conflict->at, "previous declaration here");
    }
    Symbol* sym = new Symbol;
    symbols.emplace_back(sym);
    if (!frozen_order) ++declaration_order;
    if (s != &system) sym->declared_at = binding_limit();
    sym->at = at;
    sym->name = name;
    // Body edits must not rename subsequent globals or unrelated routines.
    // Nested procedures can refer to their parent's local storage.
    // declare() supplies the routine's actual name. A discarded name here
    // would still renumber every subsequent global in a separate build.
    if (!split_units || role != Role::Routine) {
        if (s->routine && role != Role::Field)
            sym->cpp = s->routine->cpp + "_v" + std::to_string(++s->routine->locals);
        else if (Names* own = names ? names : s->module; split_units && own) {
            sym->cpp = own->prefix + (role == Role::Field ? "m" : "v") + std::to_string(++own->symbols);
        }
        else sym->cpp = fresh(role == Role::Field ? "f" : "v");
    }
    sym->role = role;
    sym->type = t;
    sym->scope = s;
    sym->visibility = s->visibility;
    sym->overload = prev;
    s->names[name] = sym;
    if (role == Role::Var || role == Role::Const) s->vars.push_back(sym);
    return sym;
}

Type* Compiler::type(Kind k, At at, String cpp) {
    Type* t = new Type;
    types.emplace_back(t);
    t->kind = k;
    t->module = active_module;
    t->late = groups != nullptr;
    t->at = at;
    if (at) t->name = at->text();
    Names* own = names ? names : active_module;
    if (!split_units || !own) t->tag = "PsT" + std::to_string(types.size());
    else {
        // Only a repeated or missing name needs a number. Local types can
        // repeat the names of others without affecting them.
        t->tag = own->prefix + "T";
        if (at && at->kind == TK::Id) t->tag += at->text();
        unsigned& used = own->types[t->tag];
        if (used++ || !at || at->kind != TK::Id) t->tag += "_" + std::to_string(used);
    }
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

Type* Compiler::pointer(Type* base, bool pointer_math) {
    if (base == b.untyped && b.ptr) return b.ptr;
    Type* t = type(Kind::Pointer);
    t->base = base;
    t->pointer_math = pointer_math;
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

// A literal, including the result of folding, has the smallest ordinal
// type that holds its value. Prefer signed when both ranges fit.
Expr Compiler::integer_literal(At at, __int128 value, bool unsigned_bits) {
    for (int bytes = 1; bytes <= 8; bytes *= 2) {
        __int128 sign = __int128(1) << (bytes * 8 - 1);
        if (value < -sign || value >= 2 * sign) continue;
        auto e = ordinal_value(integer(bytes, value >= sign), i64(value));
        e.unsigned_bits = unsigned_bits || value > INT64_MAX;
        return e;
    }
    error(*at, "integer overflow in constant expression");
}

// Two independent mixes make an accidental collision between the literals
// of one program negligible. Lengths separate prefixes.
static String literal_name(const char* prefix, StringView bytes) {
    u64 a = 0xcbf29ce484222325 ^ bytes.size(), b = 0x9e3779b97f4a7c15;
    for (u8 c : bytes) {
        a = (a ^ c) * 0x100000001b3;
        b = (b + c) * 0xff51afd7ed558ccd;
        b ^= b >> 32;
    }
    char name[40];
    std::snprintf(name, sizeof name, "%s%016llx%08x", prefix, (unsigned long long)a, unsigned(b));
    return name;
}

String Compiler::literal(StringView text) {
    String name = literal_name("ps_s", text);
    String& def = literals[name];
    if (def.empty())
        def = "static const PsLiteral<char," + std::to_string(text.size()) + "> " + name + "{{65001,1,-1," +
              std::to_string(text.size()) + "}," + quoted(text) + "};\n"
              "static const char* const " + name + "_p=" + (text.empty() ? String("nullptr") : name + ".text") + ";\n";
    return "PS_LITERAL(" + name + "_p)";
}

String Compiler::literal(const Vec<u16>& units) {
    StringView bytes(reinterpret_cast<const char*>(units.data()), units.size() * 2);
    String name = literal_name("ps_w", bytes);
    String& def = literals[name];
    if (def.empty())
        def = "static const PsLiteral<char16_t," + std::to_string(units.size()) + "> " + name + "{{1200,2,-1," +
              std::to_string(units.size()) + "}," + wide_literal(units) + "};\n"
              "static const char16_t* const " + name + "_p=" + (units.empty() ? String("nullptr") : name + ".text") + ";\n";
    return "PS_WIDE_LITERAL(" + name + "_p)";
}

Expr Compiler::text(const String& s) {
    Expr e(b.str, literal(s));
    e.literal = e.demand.constant = true;
    e.text = s;
    return e;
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
    t->first_bit = int(first);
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

// A type declared as "type T" has the values of T but overloads with it.
bool renamed(const Type* a, const Type* b) {
    if (a == b || (!a->alias_of && !b->alias_of)) return false;
    while (a->alias_of) a = a->alias_of;
    while (b->alias_of) b = b->alias_of;
    return a == b;
}

bool same_parameter_types(const Vec<Param>& a, const Vec<Param>& b) {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i)
        if (!same_storage(a[i].type, b[i].type) || renamed(a[i].type, b[i].type)) return false;
    return true;
}

bool matching(const Vec<Param>& a, const Vec<Param>& b) {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i)
        if (a[i].pass != b[i].pass || !same_storage(a[i].type, b[i].type)) return false;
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

// Other objects refer to a routine by its generated name. Derive it from the
// declaration alone, so inserting another one never renames its neighbors.
static String routine_name(const String& prefix, const Symbol* sym) {
    String name = prefix;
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
    return index ? name + "_o" + std::to_string(index) : name;
}

// Keep declaration matching local. Direct calls follow the ancestor link
// only for overload groups, while a method pointer searches by signature
// in the complete hierarchy after the name itself has been resolved.
static void link_methods(Routine* r) {
    Type* owner = r->owner;
    if (!owner->ancestor()) return;
    Symbol* parent = owner->ancestor()->member(r->name);
    if (!parent || !parent->routine) return;
    Symbol* tail = r->sym;
    while (tail->overload) tail = tail->overload;
    tail->ancestor = parent;
    if (r->is_overload) tail->extends_overloads = true;
    // An overloaded virtual passes its overload directive to a descendant
    // declaration even when that declaration only says "override".
    for (auto* s = parent; s; s = s->overload) {
        if (s->routine->is_virtual && s->routine->is_overload && owner->members->accessible(s, owner)) {
            tail->extends_overloads = r->is_overload = true;
            break;
        }
    }
}

Routine* Compiler::declare(Scope* s, Routine* r, bool header, bool omitted_result) {
    bool conversion_operator = r->operation == ":=" || r->operation == "explicit";
    Scope* dest = r->instance ? r->instance->scope : r->owner ? r->owner->members : s;
    Symbol* old = dest->local(r->name);
    if (old && old->composed) error(*r->at, "duplicate composed member '" + r->name + "'");
    Symbol* exported = !r->owner && s->module && s == s->module->impl
                     ? s->module->exports->local(r->name) : nullptr;
    Routine* prior = nullptr;
    if (!header || r->external) {
        for (auto* group : {old, exported}) {
            if (!group || group->role != Role::Routine) continue;
            // Delphi permits repeating just the name. Once a result type or
            // parameter list is supplied it must match the full declaration.
            bool abbreviated = r->at->mode.delphi && r->params.empty() && r->result == b.nothing &&
                               !r->external && !group->overload && !(old && exported);
            for (auto* x = group; x; x = x->overload)
                if (!x->routine->body && (abbreviated || matching(r->params, x->routine->params)) &&
                    (!conversion_operator || same_storage(r->result, x->routine->result))) {
                    prior = x->routine;
                    break;
                }
            if (prior) break;
        }
    }
    if (omitted_result && (!prior || !r->at->mode.delphi || !r->params.empty()))
        error(*r->at, "missing function result type");
    if (prior) {
        if (prior->external || prior->abstract)
            error(*r->at, prior->external ? "external routine is already defined" : "abstract method cannot have a body",
                  prior->at, "previous declaration");
        if (r->is_overload && !prior->is_overload && !r->owner)
            error(*r->at, "overload missing from previous declaration", prior->at, "previous declaration");
        if (r->constructor != prior->constructor || r->destructor != prior->destructor ||
            r->class_method != prior->class_method || (r->result == b.nothing && !omitted_result) != (prior->result == b.nothing))
            error(*r->at, "routine kind differs from declaration of '" + r->name + "'", prior->at, "previous declaration");
        if (!r->params.empty()) {
            for (usize i = 0; i < r->params.size(); ++i) {
                if (r->params[i].name != prior->params[i].name)
                    error(*r->params[i].at, "parameter name differs from previous declaration",
                          prior->params[i].at, "previous parameter declaration");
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
        prior->operator_result = r->operator_result;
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
        for (auto* group : {old, exported})
            for (auto* x = group; x && x->role == Role::Routine; x = x->overload)
                if (same_parameter_types(r->params, x->routine->params) &&
                    (!conversion_operator || same_storage(r->result, x->routine->result))) {
                    if (!matching(r->params, x->routine->params))
                        error(*r->at, "parameter passing modes differ for '" + r->name + "'",
                              x->at, "previous declaration with the same parameter types");
                    error(*r->at, "duplicate routine '" + r->name + "'", x->at, "previous declaration");
                }
        if (old && old->routine && r->at->mode.delphi &&
            (r->owner ? !old->routine->is_overload && !r->is_override : !old->routine->is_overload || !r->is_overload))
            error(*r->at, "all declarations of '" + r->name + "' must specify overload",
                  old->at, "previous declaration");
        r->sym = define(dest, r->at, Role::Routine, r->result, r->name);
        r->sym->routine = r;
        // Allocate once, at the first declaration. A forward's implementation
        // and a nested routine must not consume top-level names.
        if (split_units && s->module) {
            Module* m = s->module;
            r->implementation_only = !r->owner && !r->nested && s == m->impl && !m->program && !m->builtin;
            if (r->nested) r->cpp = s->routine->cpp + "_n" + std::to_string(s->routine->children.size());
            else if (r->owner) r->cpp = routine_name(r->owner->tag + "_f", r->sym);
            else r->cpp = routine_name((names ? names->prefix : m->prefix) + (r->implementation_only ? "p" : "f"), r->sym);
        }
        r->specialization_depth = method_depth + specialization_depth;
        if (r->instance) r->instance->routine = r;
        else if (r->owner) {
            link_methods(r);
            r->owner->methods.push_back(r);
        }
        if (r->nested) s->routine->children.push_back(r);
        else functions.push_back(r);
        if (r->class_init) (groups ? late_class_inits : s->module->class_inits).push_back(r);
    }
    if (r->external) {
        if (r->external_name.empty()) r->external_name = r->at->spelling();
        r->cpp = r->external_name;
    }
    r->sym->cpp = r->cpp;
    if (!header) open_routine(s, r);
    return r;
}

// Create the scope of a routine's body with its parameters, Result and Self.
void Compiler::open_routine(Scope* s, Routine* r) {
    Scope* body = r->scope = scope(s);
    body->routine = r;
    for (auto& p : r->params) {
        auto* param = define(body, p.at, Role::Var, p.type, p.name);
        param->readonly = p.pass == Pass::Const || p.pass == Pass::ConstRef;
        body->vars.pop_back(); // storage belongs to the parameter
        if (p.type == b.untyped) param->value = std::make_unique<Expr>(b.untyped, "(*(unsigned char*)" + param->cpp + ")", true);
    }
    if (r->result != b.nothing) {
        if (auto* param = body->local("result"))
            error(*param->at, "duplicate identifier '" + param->at->spelling() + "'",
                  r->at, "function implicitly declares Result");
        auto* result = define(body, r->at, Role::Result, r->result, "result");
        result->cpp = r->cpp + "_result";
        if (!r->operator_result.empty() && r->operator_result != "result") {
            if (body->local(r->operator_result)) error(*r->at, "duplicate operator result identifier");
            body->names.emplace(r->operator_result, result);
        }
    }
    if (r->owner && !r->is_static) {
        bool record = r->owner->record_receiver() && !r->class_method;
        Type* receiver = r->owner->kind == Kind::Helper ? r->owner->base : r->owner;
        auto* self = define(body, r->at, Role::Var, r->class_method ? meta(receiver) : receiver, "self");
        body->vars.pop_back();
        self->cpp = record ? "(*ps_self)" : "ps_self";
    }
    // Parameters were checked against the members visible at the method
    // declaration. Locals must see the completed class, including later fields.
    body->owner = r->owner;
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
            if (k == Kind::Bool && uns) t->high = 1;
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
    // System declares its pointer types with pointer arithmetic enabled.
    b.ptr = pointer(b.untyped, true);
    b.pchar = pointer(b.ch, true);
    b.pwide = pointer(b.wch, true);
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
    bind(b.u64, {"qword","uint64","nativeuint","ptruint","sizeuint","uintptr","tthreadid","tfpresourcehmodule"});
    bind(b.boolean, {"boolean","boolean8"});
    bind(scalar(Kind::Bool,"int8_t",1), {"bytebool"});
    bind(scalar(Kind::Bool,"int16_t",2), {"wordbool"});
    bind(scalar(Kind::Bool,"int32_t",4), {"longbool"});
    bind(scalar(Kind::Bool,"int64_t",8), {"qwordbool"});
    // These hold one bit of truth in more bytes.
    bind(scalar(Kind::Bool,"uint16_t",2,true), {"boolean16"});
    bind(scalar(Kind::Bool,"uint32_t",4,true), {"boolean32"});
    bind(scalar(Kind::Bool,"uint64_t",8,true), {"boolean64"});
    bind(b.ch, {"char","ansichar"});
    bind(b.wch, {"widechar","unicodechar"});
    bind(b.single, {"single"});
    bind(b.dbl, {"double","real","valreal"});
    bind(b.extended, {"extended","cextended"});
    b.currency = scalar(Kind::Float, "PsCurrency", 8);
    b.currency->currency = true;
    bind(b.currency, {"currency"});
    b.variant = scalar(Kind::Variant, "PsVariant", 24);
    bind(b.variant, {"variant","olevariant"});
    bind(pointer(b.variant, true), {"pvariant","polevariant"});
    // Comp is only a floating point type on x87.
    bind(scalar(Kind::Int, "int64_t", 8), {"comp"});
    bind(b.str, {"string","ansistring","utf8string","rawbytestring"});
    bind(b.wide, {"widestring","unicodestring"});
    auto* shortstr = scalar(Kind::ShortString, "PsShort<255>", 256);
    shortstr->base = b.ch;
    shortstr->high = 255;
    bind(shortstr, {"shortstring"});
    bind(b.ptr, {"pointer","codepointer"});
    bind(b.pchar, {"pchar","pansichar","putf8char","makeintresource"});
    bind(b.pwide, {"pwidechar","punicodechar"});
    bind(scalar(Kind::Opaque,"PsCritical",8), {"trtlcriticalsection"});
    b.text_file = scalar(Kind::Opaque,"PsFile",24);
    b.binary_file = scalar(Kind::Opaque,"PsBinaryFile",16);
    // FPC reserves variable names before their type is known. A size
    // inquiry during that brief interval sees one byte.
    b.pending_type = scalar(Kind::Forward, "void", 1);
    bind(b.text_file, {"text","textfile"});
    bind(b.binary_file, {"file"});
    for (auto* name : {"byte","shortint","smallint","word","longint","cardinal","integer","longword","dword",
                       "int64","qword","single","double","extended","boolean","longbool","pointer","string",
                       "ansistring","widestring","unicodestring","shortstring","ptrint","ptruint","sizeint","sizeuint",
                       "int8","int16","int32","uint8","uint16","uint32","uint64","trtlcriticalsection","currency","comp","wordbool","bytebool"})
        bind(pointer(system.local(name)->type, true), {("p" + String(name)).c_str()});
    auto var = [&](const char* name, Type* t, const char* cpp) {
        auto* sym = define(&system, nullptr, Role::Var, t, name);
        sym->cpp = cpp;
    };
    var("randseed", b.u32, "ps_randseed");
    var("exitcode", b.i32, "ps_exitcode");
    var("exitproc", b.ptr, "ps_exitproc");
    var("filemode", b.u8, "ps_filemode");
    var("defaultsystemcodepage", b.u16, "ps_default_codepage");
    for (auto* name : {"input","stdin"}) var(name, b.text_file, "ps_input");
    for (auto* name : {"output","stdout"}) var(name, b.text_file, "ps_output");
    for (auto* name : {"erroutput","stderr"}) var(name, b.text_file, "ps_erroutput");
    auto constant = [&](const char* name, Expr value) -> Expr& {
        auto* sym = define(&system, nullptr, Role::Const, value.type, name);
        sym->value = std::make_unique<Expr>(std::move(value));
        return *sym->value;
    };
    auto number = [&](const char* name, Type* t, i64 n) {
        auto& e = constant(name, Expr(t, std::to_string(n)));
        e.value = n;
        e.constant = e.literal = e.demand.constant = true;
        if (t == b.ch) e.text += char(n);
    };
    number("nilhandle", b.u64, 0);
    auto resource = [&](const char* name, int id) {
        auto& e = constant(name, Expr(b.pchar, "((char*)(uintptr_t)" + std::to_string(id) + ")"));
        e.value = id;
        e.numeric_address = e.static_value = e.demand.constant = true;
    };
    resource("rt_cursor", 1);
    resource("rt_bitmap", 2);
    resource("rt_icon", 3);
    resource("rt_menu", 4);
    resource("rt_dialog", 5);
    resource("rt_string", 6);
    resource("rt_fontdir", 7);
    resource("rt_font", 8);
    resource("rt_accelerator", 9);
    resource("rt_rcdata", 10);
    resource("rt_messagetable", 11);
    resource("rt_group_cursor", 12);
    resource("rt_group_icon", 14);
    resource("rt_version", 16);
    resource("rt_anicursor", 21);
    resource("rt_aniicon", 22);
    resource("rt_html", 23);
    resource("rt_manifest", 24);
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
    constant("lineending", text("\n"));
    auto& pi = constant("pi", Expr(b.extended, "3.14159265358979323846"));
    pi.real = real_literal("3.14159265358979323846");
    pi.literal = pi.demand.constant = true;
    setup_objects();
    setup_platform();
    // The runtime defines the storage of the variables above.
    system.vars.clear();
    // The rest is ordinary Pascal, declared in the same scope.
    load("<system>", String(library_unit("system")));
    b.vararg = system.local("tvarrec")->type;
    b.guid = system.local("tguid")->type;
    b.iinterface = system.local("iinterface")->type;
}

} // namespace Ftl::Pascal
