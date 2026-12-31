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
            else name += argument.value.constant ? std::to_string(argument.value.value) : cpp::text(argument.value.code);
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
    case Kind::BinaryFile: return t->base ? "file of " + display_type(t->base) : "file";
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
            for (const auto& use : s->uses) consider(use.unit->exports);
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
    // Skip overloads added after the deferred body was declared.
    Symbol* sym = it->second;
    while (sym && sym->declared_at > limit) sym = sym->overload;
    return sym;
}

// Methods can access members of all enclosing types.
static Type* enclosing_type(const Type* t) {
    return t->members && t->members->parent ? t->members->parent->owner : nullptr;
}

// A type with a different generic arity does not hide an outer declaration.
Symbol* Scope::type(At id, usize arity, u32 limit, bool qualified) const {
    const String& name = id->text();
    Symbol* nearest = nullptr;
    auto visit = [&](Symbol* sym) -> Symbol* {
        if (!sym || sym->role != Role::Type) return nullptr;
        if (!nearest) nearest = sym;
        // In TCache<T> = class(TCache), the base is the non-generic sibling.
        auto* instance = sym->type->instance;
        if (!arity && instance && instance->self == sym) {
            Symbol* plain = instance->declaration->binding->type_variant(false);
            if (plain->type->kind != Kind::Generic) return plain;
        }
        for (auto* s = sym; s; s = s->overload)
            if ((s->type->kind == Kind::Generic ? s->type->generic->parameters.size() : 0) == arity) return s;
        // The unqualified name inside a specialization also denotes the generic.
        return instance && instance->self == sym && instance->arguments.size() == arity ? sym : nullptr;
    };
    for (auto* s = this; s; s = s->parent) {
        // Resolve aliases at the System boundary so imported types and local names keep their declarations.
        if (!s->parent && name == "string" && !id->mode.long_strings) return s->local("shortstring");
        if (!s->parent && id->mode.unicode_strings) {
            if (name == "char") return s->local("widechar");
            if (name == "string") return s->local("unicodestring");
            if (!qualified && name == "pchar") return s->local("pwidechar");
            if (!qualified && name == "ppchar") return s->local("ppwidechar");
        }
        if (auto* found = visit(s->local(name, limit))) return found;
        if (!qualified)
            for (Type* t = s->owner; t; t = enclosing_type(t))
                if (auto* found = visit(visible_member(t, name))) return found;
        // Search the unit interface before implementation imports.
        bool implementation = s->module && s == s->module->impl;
        if (implementation)
            if (auto* found = visit(s->module->exports->local(name, limit))) return found;
        if (qualified) break;
        for (usize i = s->uses.size(); i; --i)
            if (auto* found = visit(s->uses[i - 1].unit->exports->local(name, limit))) return found;
    }
    return nearest;
}

// Only direct imports are visible, even if other units are loaded.
Scope* Scope::unit(const String& name) const {
    for (auto* s = this; s && s->module; s = s->parent) {
        Module* m = s->module;
        if (!m->program && s == m->impl && m->name == name) return m->impl;
        if (!m->program && s == m->exports && m->name == name) return m->exports;
        for (const auto& use : s->uses)
            if (use.name == name || (use.unit->builtin && name.starts_with("system.") && library_name(name) == use.name))
                return use.unit->exports;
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
    // The receiver's unit has access to inherited protected members.
    if (v == Visibility::Protected && (sym->scope->module == here ||
        (receiver->members && receiver->members->module == here && inherits(receiver, declaring)))) return true;
    for (auto* s = this; !accessor && s; s = s->parent) accessor = s->owner;
    for (auto* t = accessor; t; ) {
        if (t == declaring) return true;
        Scope* enclosing = t->members ? t->members->parent : nullptr;
        t = enclosing ? enclosing->owner : nullptr;
    }
    // Strict protected access requires a receiver typed as Self or an ancestor.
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
    // Inaccessible declarations do not shadow visible names.
    for (auto* t = receiver; t; t = t->ancestor())
        if (t->members)
            for (auto* s = t->members->local(name); s; s = s->overload)
                if (accessible(s, receiver)) return s;
    return nullptr;
}

Symbol* Scope::lookup(const String& name, u32 limit, Vec<Symbol*>* candidates, bool qualified, bool multi) const {
    Symbol* first = nullptr;
    // Keep private overloads out of the interface chain used by importers.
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
            if (visit(member(s->owner, name, limit, multi))) break;
            Type* t = enclosing_type(s->owner);
            while (t && !visit(member(t, name, limit, multi))) t = enclosing_type(t);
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
            if (visit(s->uses[i - 1].unit->exports->local(name, limit))) return first;
    }
    return first;
}

Symbol* Type::member(const String& name) const {
    for (auto* t = this; t; t = t->ancestor())
        if (t->members)
            if (auto* sym = t->members->local(name)) return sym;
    return nullptr;
}

// Helpers follow lexical scope and uses order. Without MultiHelpers the
// nearest helper hides earlier ones even if it lacks the requested member.
static void visit_helpers(const Scope* scope, Type* extended, u32 limit, auto visit) {
    if (!extended->has_helpers) return;
    auto visible = [&](Type* t) {
        for (auto* s = t->members->parent; s && s->members(); s = s->parent) {
            Symbol* declaration = s->local(t->name);
            if (!declaration || !scope->accessible(declaration, s->owner)) return false;
            t = s->owner;
        }
        return true;
    };
    auto active = [&](const Scope* s) {
        for (usize i = s->helpers.size(); i; --i) {
            const auto& helper = s->helpers[i - 1];
            if (helper.declared_at <= limit && helper.type->base == extended &&
                visible(helper.type) && visit(helper.type)) return true;
        }
        return false;
    };
    for (auto* s = scope; s; s = s->parent) {
        if (active(s)) return;
        if (s->module && s == s->module->impl && active(s->module->exports)) return;
        for (usize i = s->uses.size(); i; --i)
            if (active(s->uses[i-1].unit->exports)) return;
    }
}

Symbol* Scope::active_helper(Type* extended, const String& name, u32 limit, bool multi) const {
    Symbol* result = nullptr;
    visit_helpers(this, extended, limit, [&](Type* h) {
        if (name.empty()) {
            for (; h && !result; h = h->parent_helper) result = h->default_prop;
        } else result = helper_member(h, name);
        return result || !multi;
    });
    return result;
}

// Keep use-site overloads out of the declaration chain. Two importing
// modules can see different helpers for exactly the same receiver.
Vec<Symbol*> Scope::helper_overloads(const Expr& callee, u32 limit) const {
    Symbol* first = callee.sym;
    Vec<Symbol*> choices;
    auto add = [&](Symbol* group) {
        for (auto* s = group; s; s = s->overload)
            if (!contains(choices, s)) choices.push_back(s);
    };
    add(first);
    auto* target = first->scope->owner->base;
    visit_helpers(this, target, limit, [&](Type* h) {
        auto* group = helper_member(h, first->name);
        if (group && group->routine && group->routine->is_overload) add(group);
        return false;
    });
    // Preserve overloads inherited from the extended class.
    Overloads inherited(callee);
    while (auto* s = inherited.next())
        if (!contains(choices, s)) choices.push_back(s);
    return choices;
}

Symbol* Scope::helper_member(Type* helper, const String& name) const {
    for (auto* h = helper; h; h = h->parent_helper)
        for (auto* s = h->members->local(name); s; s = s->overload)
            if (accessible(s, h)) return s;
    return nullptr;
}

Symbol* Scope::member(Type* receiver, const String& name, u32 limit, bool multi) const {
    // A parent helper can extend an ancestor of the current receiver.
    // After searching the helpers, resume at the actual extended class.
    if (receiver->kind == Kind::Helper) {
        if (auto* sym = helper_member(receiver, name)) return sym;
        receiver = receiver->base;
    }
    Type* instance = receiver->kind == Kind::ClassRef ? receiver->base : receiver;
    if (instance->completed_at > limit) return nullptr;
    for (auto* t = receiver; t; t = t->ancestor()) {
        if (auto* sym = active_helper(t, name, limit, multi)) return sym;
        if (t->members)
            for (auto* s = t->members->local(name); s; s = s->overload)
                if (accessible(s, receiver)) return s;
    }
    return nullptr;
}

At Compiler::synthetic(String name, At site) {
    Token* id = new Token;
    if (site) id->mode = site->mode;
    synthetics.emplace_back(id);
    id->word = scanner.words.identifier(name);
    id->kind = TK::Id;
    static const String system_file = "<System>";
    id->file = &system_file;
    id->line = id->column = 1;
    return id;
}

Scope* Compiler::scope(Scope* parent, Module* m) {
    Scope* s = &scopes.emplace_back();
    s->parent = parent;
    s->module = m ? m : parent ? parent->module : nullptr;
    if (parent) s->routine = parent->routine;
    return s;
}

Symbol* Compiler::define(Scope* s, At at, Role role, Type* t, String as) {
    if (!at) at = synthetic(as);
    // A function can have a return value without declaring an implicit Result.
    String name = as.empty() && role != Role::Result ? at->text() : fold(as);
    Symbol* prev = name.empty() ? nullptr : s->local(name);
    // Check duplicates against the unit interface, keeping private and
    // exported overload chains separate.
    if (!prev && s->module && s == s->module->impl) {
        Symbol* api = s->module->exports->local(name);
        if (api && (role != Role::Routine || api->role != Role::Routine)) prev = api;
    }
    if (!prev && !at->mode.duplicate_locals && s->owner && s->owner->kind != Kind::Helper &&
        s->routine && s == s->routine->scope) {
        // A nested routine can hide an inherited member even with DuplicateLocals off.
        Symbol* member = s->visible_member(s->owner, name);
        if (member && (role != Role::Routine || member->scope->owner == s->owner))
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
    Symbol* sym = &symbols.emplace_back();
    if (!frozen_order) ++declaration_order;
    if (s != &system) sym->declared_at = binding_limit();
    sym->at = at;
    sym->name = name;
    // In separate builds, declare() assigns routine names. A temporary
    // name here would renumber unrelated globals after a body edit.
    if (!split_units || role != Role::Routine) {
        if (s->routine && role != Role::Field) {
            // Nested routines see the variables of the enclosing ones.
            Routine* outermost = s->routine;
            while (outermost->parent) outermost = outermost->parent;
            sym->cpp = "l" + std::to_string(++outermost->locals);
        }
        else if (Names* own = names ? names : s->module; split_units && own) {
            sym->cpp = own->prefix + (role == Role::Field ? "m" : "v") + std::to_string(++own->symbols);
        }
        else sym->cpp = fresh(role == Role::Field ? "f" : "v");
    }
    sym->role = role;
    if (role == Role::Property) sym->property = std::make_unique<Property>();
    sym->type = t;
    sym->scope = s;
    sym->visibility = s->visibility;
    sym->overload = prev;
    if (!name.empty()) s->names[name] = sym;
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
        // Number only duplicate and anonymous types.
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

// Recompute array and pointer names after resolving forward references.
void Type::refresh_cpp() {
    if (kind == Kind::Pointer) cpp = base->cpp + "*";
    else if (array()) {
        cpp = element_bits ? "PsBitArray<" : kind == Kind::Array ? "PsArray<" : kind == Kind::Open ? "PsOpen<" : "PsDyn<";
        cpp += base->cpp;
        if (kind == Kind::Array) cpp += "," + std::to_string(u64(high) - u64(low) + 1);
        if (element_bits) cpp += "," + std::to_string(element_bits);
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

Native native(const Type* t) {
    if (t->real() && !t->currency) return {u8(t->bytes), false, true};
    if (!t->ordinal()) return {};
    // Integer promotion converts all smaller ordinals to signed int.
    return t->bytes < 4 ? Native{4} : Native{u8(t->bytes), t->uns};
}

Native common(Native a, Native b) {
    if (a.real || b.real) return a.real && (!b.real || a.bytes > b.bytes) ? a : b;
    if (a.bytes != b.bytes) return a.bytes > b.bytes ? a : b;
    return {a.bytes, a.uns || b.uns};
}

// A literal of exactly the given type. Int and unsigned literals already
// have the type of the 32-bit integers.
Code number_code(const Type* t, i64 value) {
    if (t->native_bool() && (value == 0 || value == 1)) return cpp::flag(value);
    bool word32 = t->ordinal() && t->bytes == 4;
    if (word32 && t->uns) return cpp::number(cpp::literal_unsigned, value);
    if (t->kind == Kind::Char && !t->wide && value >= ' ' && value < 127 && value != '\'' && value != '\\')
        return cpp::number(cpp::literal_char, value);
    bool small = fits_int(t, value);
    Code number = cpp::number(small ? cpp::literal_int : cpp::literal_wide, value);
    return small && word32 ? number : cpp::cast(t, number, native(t).bytes != 0);
}

// In comparisons and subscripts no destination requires an exact storage type.
Code promoted_number(const Type* t, i64 value) {
    if (fits_int(t, value) && t->kind != Kind::Bool)
        return cpp::number(cpp::literal_int, value);
    return number_code(t, value);
}

// Use the smallest ordinal type for folded literals, preferring signed types.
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

// Combine two hashes to reduce collisions between literals.
static String literal_hash(StringView bytes) {
    u64 a = 0xcbf29ce484222325 ^ bytes.size(), b = 0x9e3779b97f4a7c15;
    for (u8 c : bytes) {
        a = (a ^ c) * 0x100000001b3;
        b = (b + c) * 0xff51afd7ed558ccd;
        b ^= b >> 32;
    }
    char name[32];
    std::snprintf(name, sizeof name, "%016llx%08x", (unsigned long long)a, unsigned(b));
    return name;
}

// `bytes` identifies the text and `quoted` is its C++ spelling.
Code Compiler::literal(StringView bytes, usize length, const String& quoted, bool wide) {
    String name = (wide ? "w" : "s") + literal_hash(bytes);
    // Separate objects need names that do not depend on unrelated literals.
    if (!split_units) {
        u32& number = literal_numbers[name];
        if (!number) number = u32(literal_numbers.size());
        name = (wide ? "w" : "s") + std::to_string(number);
    }
    name = "ps_" + name;
    String pointer = name + "_p";
    String& definition = literals[pointer];
    if (definition.empty()) {
        String n = std::to_string(length);
        String unit = wide ? "char16_t" : "char";
        // Keep the pointer separate. The C++ frontend folds it, while a member
        // of the literal leaves a load for every use to the optimizer.
        definition = "static const PsLiteral<" + unit + "," + n + "> " + name + "{{" + (wide ? "1200,2" : "65001,1") + ",-1," + n + "}," +
                     quoted + "};static const " + unit + "*const " + name + "_p=" + (length ? name + ".text" : String("nullptr")) + ";\n";
    }
    return cpp::literal(pointer, wide);
}

Code Compiler::literal(StringView text) {
    Code x = literal(text, text.size(), quoted(text), false);
    if (text.size() <= 64 && std::ranges::all_of(text, [](char c) { return u8(c) < 128; })) plain_text.emplace(cpp::leaf(x), text);
    return x;
}

Code Compiler::literal(const Vec<u16>& units) {
    StringView bytes(reinterpret_cast<const char*>(units.data()), units.size() * 2);
    return literal(bytes, units.size(), wide_literal(units), true);
}

Expr Compiler::text(const String& s) {
    Expr e(b.str, literal(s));
    e.literal = e.demand.constant = true;
    e.text = s;
    return e;
}

Type* Compiler::array(Kind k, Type* base, i64 lo, i64 hi, At named) {
    Type* t = type(k, named);
    t->low = lo;
    t->high = hi;
    t->base = base;
    t->refresh_cpp();
    t->bytes = k == Kind::Array ? 0 : k == Kind::Open ? 16 : 8;
    return t;
}

Type* Compiler::set_type(Type* base, i64 lo, i64 hi, At at) {
    if (lo < 0 || hi > 255 || hi < lo) error(*at, "set elements must be in 0..255");
    // PACKSET n aligns storage to n-byte boundaries without changing the
    // declared element range. Unpacked sets start at bit zero.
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

// Scalar aliases can share storage implicitly. Array conversions follow
// the dialect's array compatibility rules even when declared with "type T".
bool renamed(const Type* a, const Type* b) {
    if (a == b || (!a->alias_of && !b->alias_of) || a->array()) return false;
    while (a->alias_of) a = a->alias_of;
    while (b->alias_of) b = b->alias_of;
    return a == b;
}

// Independently declared dynamic arrays can share storage, but they
// identify distinct overloads and must match by name in a repeated header.
static bool same_parameter_type(Type* a, Type* b) {
    return a->kind == Kind::Dynamic ? a == b : same_storage(a, b);
}

bool same_parameter_types(const Vec<Param>& a, const Vec<Param>& b) {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i)
        if (!same_parameter_type(a[i].type, b[i].type) || renamed(a[i].type, b[i].type)) return false;
    return true;
}

bool matching(const Vec<Param>& a, const Vec<Param>& b) {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i)
        if (a[i].pass != b[i].pass || !same_parameter_type(a[i].type, b[i].type)) return false;
    return true;
}

static bool same_default(const Expr& a, const Expr& b) {
    if (a.constant && b.constant) return a.value == b.value;
    if (a.numeric_address && b.numeric_address) return a.value == b.value;
    if (a.real && b.real) return x87_cmp(*a.real, *b.real) == 0;
    if (a.literal && b.literal && a.type->str() && b.type->str()) return a.text == b.text;
    if (a.type->kind == Kind::Set && b.type->kind == Kind::Set && !a.text.empty() && !b.text.empty())
        return a.text == b.text;
    return cpp::same(a.code, b.code);
}

// Base linkage names on declarations so unrelated edits leave them stable.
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

// Match declarations locally. Direct calls search ancestors for overloads,
// but method pointers search the full hierarchy by signature.
static void link_methods(Routine* r) {
    Type* owner = r->owner;
    if (!owner->ancestor()) return;
    Symbol* parent = owner->ancestor()->member(r->name);
    if (!parent || !parent->routine) return;
    Symbol* tail = r->sym;
    while (tail->overload) tail = tail->overload;
    tail->ancestor = parent;
    if (r->is_overload) tail->extends_overloads = true;
    // An override inherits the overload directive.
    for (auto* s = parent; s; s = s->overload) {
        if (s->routine->is_virtual && s->routine->is_overload && owner->members->accessible(s, owner)) {
            tail->extends_overloads = r->is_overload = true;
            break;
        }
    }
}

Routine* Compiler::declare(Scope* s, Routine&& signature, bool header, bool omitted_result) {
    Routine* r = &signature;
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
            // With REPEATFORWARD off a name alone suffices. A result type or
            // parameter list still has to match the full declaration.
            bool abbreviated = !r->at->mode.repeat_forward && r->params.empty() && r->result == b.nothing &&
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
    if (omitted_result && (!prior || r->at->mode.repeat_forward || !r->params.empty()))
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
            prior->params = std::move(r->params);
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
        if (r->external || !r->external_name.empty()) {
            if (!prior->external_name.empty() && (r->external || r->external_name != prior->external_name))
                error(*r->at, "conflicting routine alias", prior->sym->at, "previous declaration");
            prior->external_name = r->external_name;
            prior->external = r->external;
            prior->library = r->library;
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
        // Only a new declaration needs permanent storage and a linkage name.
        r = &routines.emplace_back(std::move(signature));
        if (!split_units) r->cpp = "ps_fn" + std::to_string(routines.size());
        r->sym = define(dest, r->at, Role::Routine, r->result, r->name);
        r->sym->routine = r;
        // Allocate top-level names once, including for forward declarations.
        if (split_units && s->module) {
            Module* m = s->module;
            r->implementation_only = !r->owner && !r->nested && s == m->impl && !m->program && !m->builtin;
            if (r->nested) r->cpp = s->routine->cpp + "_n" + std::to_string(s->routine->children.size());
            // Generic methods use the specialization prefix even when their
            // parameters do not mention the type argument.
            else if (r->owner && !r->instance) r->cpp = routine_name(r->owner->tag + "_f", r->sym);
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
        // Keep the unique Pascal name when several declarations share a native label.
        if ((!s->module || s->module->builtin) && r->external_name.starts_with("ps_")) {
            r->cpp = r->external_name;
            r->precision_math = r->external_name.starts_with(Routine::math_prefix);
        }
    }
    r->sym->cpp = r->cpp;
    if (!header) open_routine(s, r);
    return r;
}

void Compiler::open_routine(Scope* s, Routine* r) {
    Scope* body = r->scope = scope(s);
    body->routine = r;
    for (auto& p : r->params) {
        auto* param = define(body, p.at, Role::Var, p.type, p.name);
        param->readonly = p.pass == Pass::Const || p.pass == Pass::ConstRef;
        param->exposed = p.cpp_reference();
        body->vars.pop_back(); // storage belongs to the parameter
        if (p.type == b.untyped) param->value = std::make_unique<Stored>(Expr(b.untyped, cpp::prefix('*', cpp::cast("unsigned char*", cpp::name(param))), true));
    }
    if (r->result != b.nothing) {
        bool implicit = r->at->mode.implicit_result;
        if (auto* param = implicit ? body->local("result") : nullptr)
            error(*param->at, "duplicate identifier '" + param->at->spelling() + "'",
                  r->at, "function implicitly declares Result");
        r->result_var = define(body, r->at, Role::Result, r->result, implicit ? "result" : "");
        if (!r->operator_result.empty() && r->operator_result != r->result_var->name) {
            if (body->local(r->operator_result)) error(*r->at, "duplicate operator result identifier");
            body->names.emplace(r->operator_result, r->result_var);
        }
    }
    if (r->owner && !r->is_static) {
        bool record = r->owner->record_receiver() && !r->class_method;
        Type* receiver = r->owner->kind == Kind::Helper ? r->owner->base : r->owner;
        auto* self = define(body, r->at, Role::Var, r->class_method ? meta(receiver) : receiver, "self");
        body->vars.pop_back();
        self->cpp = record ? "(*ps_self)" : "ps_self";
        if (record) self->value = std::make_unique<Stored>(Expr(receiver, cpp::deref(cpp::name("ps_self")), true));
        self->exposed = record;
    }
    // Check parameters against members visible at declaration time and
    // locals against the completed class.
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
    // Integer casts and untyped writes can store any byte in a Pascal Boolean.
    b.boolean = scalar(Kind::Bool, "uint8_t", 1, true);
    b.ch = scalar(Kind::Char, "char", 1, true);
    b.wch = scalar(Kind::Char, "char16_t", 2, true);
    b.wch->wide = true;
    b.single = scalar(Kind::Float, "float", 4);
    b.dbl = scalar(Kind::Float, "double", 8);
    b.extended = scalar(Kind::Float, "double", 8);
    b.extended->extended = true;
    auto byte_string = [&](u16 page) {
        auto* t = type(Kind::String, nullptr, "PsStr");
        t->base = b.ch;
        t->code_page = page;
        return t;
    };
    b.str = byte_string(0);
    b.utf8 = byte_string(cp_utf8);
    b.raw = byte_string(cp_none);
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
    // True is 1 for Boolean16/32/64.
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
    // Comp is a floating-point type only on x87.
    bind(scalar(Kind::Int, "int64_t", 8), {"comp"});
    bind(b.str, {"string","ansistring"});
    bind(b.utf8, {"utf8string"});
    bind(b.raw, {"rawbytestring"});
    bind(b.wide, {"widestring","unicodestring"});
    b.shortstr = scalar(Kind::ShortString, "PsShort<255>", 256);
    b.shortstr->base = b.ch;
    b.shortstr->high = 255;
    bind(b.shortstr, {"shortstring"});
    bind(b.ptr, {"pointer","codepointer"});
    bind(b.pchar, {"pchar","pansichar","putf8char","makeintresource"});
    Type* argv_type = pointer(b.pchar, true);
    bind(argv_type, {"ppchar","ppansichar"});
    bind(b.pwide, {"pwidechar","punicodechar"});
    bind(scalar(Kind::Opaque,"PsCritical",8), {"trtlcriticalsection"});
    b.text_file = scalar(Kind::TextFile,"PsFile",920);
    b.binary_file = scalar(Kind::BinaryFile,"PsBinaryFile",632);
    // FPC returns 1 for SizeOf before resolving the variable type.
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
    var("argc", b.i32, "ps_argc");
    var("argv", argv_type, "ps_argv");
    var("filemode", b.u8, "ps_filemode");
    var("defaultunicodecodepage", b.u16, "ps_unicode_codepage");
    var("defaultsystemcodepage", b.u16, "ps_default_codepage");
    for (const auto& file : standard_files) var(file.name, b.text_file, file.cpp);
    system.names.emplace("stdin", system.local("input"));
    var("inoutres", b.u16, "ps_ioerror");
    auto constant = [&](const char* name, Expr value) -> Expr& {
        auto* sym = define(&system, nullptr, Role::Const, value.type, name);
        sym->value = std::make_unique<Stored>(std::move(value));
        return *sym->value;
    };
    auto number = [&](const char* name, Type* t, i64 n) {
        auto& e = constant(name, Expr(t, number_code(t, n)));
        e.value = n;
        e.constant = e.literal = e.demand.constant = true;
        if (t == b.ch) e.text += char(n);
    };
    number("nilhandle", b.u64, 0);
    auto resource = [&](const char* name, int id) {
        auto& e = constant(name, Expr(b.pchar, cpp::cast("char*", cpp::cast("uintptr_t", cpp::number(cpp::literal_int, id)))));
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
    number("cp_utf8", b.u16, cp_utf8);
    number("cp_none", b.u16, cp_none);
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
    auto& pi = constant("pi", Expr(b.extended, cpp::text("3.14159265358979323846", Level::Primary)));
    pi.real = real_literal("3.14159265358979323846");
    pi.literal = pi.demand.constant = true;
    setup_objects();
    setup_platform();
    // The runtime provides storage for these variables.
    system.vars.clear();
    load("<system>", library_unit("system"));
    b.vararg = system.local("tvarrec")->type;
    b.guid = system.local("tguid")->type;
    b.iinterface = system.local("iinterface")->type;
}

} // namespace Ftl::Pascal
