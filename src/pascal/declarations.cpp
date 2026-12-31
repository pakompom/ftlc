// MIT License, see LICENSE
#include "pascal/declarations.h"

namespace Ftl::Pascal {

namespace decl {

static bool section_end(const Token& t) {
    if (t.kind != TK::Id) return true;
    if (t.escaped) return false;
    const String& w = t.text();
    return w == "type" || w == "const" || w == "var" || w == "threadvar" || w == "resourcestring"
        || w == "label" || w == "begin" || w == "end" || w == "implementation" || w == "initialization"
        || w == "finalization" || w == "class" || w == "asm" || routine_keyword(w) ||
        (w == "generic" && !t.mode.delphi && (routine_keyword((&t)[1].text()) || (&t)[1].text() == "class"));
}

Vec<At> names(Parser& p) {
    Vec<At> result;
    do result.push_back(p.ident()); while (p.take(","));
    return result;
}

static bool more_declarations(Parser& p) {
    p.settle();
    return !p.done() && !section_end(*p.pos);
}

Vec<String> attributes(Parser& p) {
    Vec<String> result;
    if (!p.pos->mode.prefixed_attributes) p.fail("attributes require the prefixedattributes mode switch");
    if (p.proc || p.instance) p.fail("attributes on local or specialized types are unsupported");
    NodeScope nodes;
    while (p.take("[")) {
        do {
            At id = p.ident();
            Scope* unit = p.unit_qualifier(id);
            if (unit) id = p.ident();
            Scope* scope = unit ? unit : p.scope;
            Token suffixed = *id;
            suffixed.word = p.c.scanner.words.identifier(id->text() + "attribute");
            Symbol* attr = scope->type(&suffixed, 0, p.binding_limit, unit != nullptr);
            if (!attr) attr = scope->type(id, 0, p.binding_limit, unit != nullptr);
            if (!attr || attr->type->kind != Kind::Class || !inherits(attr->type, p.c.system.local("tcustomattribute")->type))
                error(*id, "expected a TCustomAttribute descendant");
            p.scope->require_access(attr, id);
            Token create = *id;
            create.word = p.c.scanner.words.identifier("Create");
            Expr receiver(attr->type, attr->type->class_table());
            receiver.is_type = true;
            Expr ctor = p.field(receiver, &create);
            if (!ctor.sym || !ctor.sym->routine || !ctor.sym->routine->constructor)
                error(*id, "attribute requires a Create constructor");
            ctor.origin = id;
            Vec<Expr> args;
            if (p.take("(") && !p.take(")")) {
                do args.push_back(p.constant_value(nullptr, true)); while (p.take(","));
                p.expect(")");
            }
            Expr value = p.call(std::move(ctor), std::move(args));
            // Metadata in another unit can call the factory without seeing
            // the constructor or its private argument types.
            Names& names = *p.scope->module;
            String name = names.prefix + "attr" + std::to_string(++names.routines);
            p.c.attribute_factories += "PsObject* " + name + "(){return " + cpp::text(p.scheduled(value.code)) + ";}\n";
            result.push_back(std::move(name));
        } while (p.take(","));
        p.expect("]");
    }
    return result;
}

// Ignore shadowing fields and parameters in type positions.
static Type* visible_type(Scope* scope, At id, u32 limit, usize arguments = 0, bool warn = false) {
    for (Scope* s = scope; s; s = s->parent) {
        Symbol* sym = s->lookup(id->text(), limit);
        if (!sym) break;
        if (sym->role == Role::Var && sym->type->kind == Kind::Forward)
            error(*id, "variable '" + id->spelling() + "' is not a type", sym->at, "variable declared here");
        if (sym->role == Role::Type) {
            sym = s->type(id, arguments, limit);
            scope->require_access(sym, id);
            if (warn && sym->type->kind != Kind::Generic) sym->warn_deprecated(id);
            return sym->type;
        }
    }
    return nullptr;
}

Type* lookup_type(Parser& p) {
    bool explicit_specialize = !p.pos->mode.delphi && p.take("specialize");
    At id = p.ident();
    Type* t = nullptr;
    if (Scope* members = p.unit_qualifier(id)) {
        if (p.pos[1].kind == TK::Id) explicit_specialize |= p.take("specialize");
        id = p.ident();
        Symbol* sym = members->type(id, p.generic_arity(), p.binding_limit, true);
        if (sym) {
            if (sym->type->kind != Kind::Generic) sym->warn_deprecated(id);
            t = sym->type;
        }
    } else {
        t = visible_type(p.scope, id, p.binding_limit, p.generic_arity(), true);
        if (!t && p.is(".")) error(*id, "unknown unit '" + id->spelling() + "'");
    }
    if (t) t = p.specialization(t, id, explicit_specialize);
    while (t && !p.pending_angle && p.take(".")) {
        explicit_specialize = !p.pos->mode.delphi && p.pos[1].kind == TK::Id && p.take("specialize");
        id = p.ident();
        Symbol* sym = p.scope->visible_member(t, id->text());
        if (!sym)
            if (auto* hidden = t->member(id->text())) p.scope->require_access(hidden, id, nullptr, t);
        if (!sym || sym->role != Role::Type) error(*id, "unknown nested type '" + id->spelling() + "'");
        sym = sym->type_variant(p.is("<"));
        if (sym->type->kind != Kind::Generic) sym->warn_deprecated(id);
        t = sym->type;
        t = p.specialization(t, id, explicit_specialize);
    }
    if (t == p.b.pending_type) error(*id, "incomplete type '" + id->spelling() + "'");
    if (t) return t;
    Independent report(p.c);
    error(*id, "unknown type '" + id->spelling() + "'");
}

// In a parameter list, array of T declares an open array. Helpers have no storage.
Type* stored(Type* t, At at) {
    Type* element = t;
    while (element->array()) element = element->base;
    if (element->kind == Kind::Helper) error(*at, "helper type '" + display_type(element) + "' cannot be used here");
    return t;
}

Type* signature_type(Parser& p, bool result, Pass pass) {
    bool open = !result && p.take("array");
    if (open) {
        p.expect("of");
        if (p.take("const")) return p.c.array(Kind::Open, p.b.vararg);
    }
    At at = p.pos;
    if (at->kind != TK::Id || p.is("array") || p.is("record") || p.is("set") ||
        p.is("procedure") || p.is("function") || (p.is("string") && p.peek(1) == "["))
        p.fail("expected a named parameter or result type");
    Type* t = (p.is("string") || (p.is("type") && p.peek(1) == "of")) ? p.parse_type() : lookup_type(p);
    stored(t, at);
    if (open) return p.c.array(Kind::Open, t);
    if (t->file()) {
        if (result) error(*at, "a function cannot return a file");
        if (pass != Pass::Var && pass != Pass::Out) error(*at, "a file parameter must use var or out");
    }
    return t;
}

} // namespace decl

Type* signature_type(Parser& p) { return decl::signature_type(p, true); }

namespace decl {

static Type* reference_type(Parser& p, bool metaclass) {
    if (p.pending_pointers && p.pos->kind == TK::Id && p.peek(1) != "."
        && p.peek(1) != "<" && (p.pos->mode.delphi || !p.is("specialize"))
        && !p.is("record") && !p.is("array") && !p.is("set") && !p.is("type")) {
        At id = p.ident();
        Type* base = visible_type(p.scope, id, p.binding_limit);
        if (!base) base = p.c.type(Kind::Forward, id);
        Type* ptr = metaclass ? p.c.type(Kind::ClassRef) : p.c.pointer(base);
        ptr->base = base;
        ptr->at = id;
        p.pending_pointers->push_back({ptr, p.scope});
        return ptr;
    }
    if (!metaclass) return p.c.pointer(p.parse_type());
    At id = p.pos;
    Type* t = lookup_type(p);
    if (t->kind != Kind::Class) error(*id, "expected a class type");
    return p.c.meta(t);
}

static void refresh_reference(Type* t, At id, int depth = 0) {
    if (!t->array() && t->kind != Kind::Pointer) return;
    if (depth > 256) error(*id, "circular or excessively nested pointer type");
    refresh_reference(t->base, id, depth + 1);
    t->refresh_cpp();
}

static void end_type(Parser& p, Symbol* binding) {
    while (hint(p, binding)) {}
    p.expect(";");
}

Generic* new_generic(Parser& p, At id, Vec<Generic::Parameter> parameters, bool routine) {
    if (routine) id->word->folded->generic_routine = true;
    p.c.generics.push_back(std::make_unique<Generic>());
    Generic* g = p.c.generics.back().get();
    g->at = id;
    g->module = p.c.active_module;
    g->routine = routine;
    g->parameters = std::move(parameters); // distinguishes overloads by arity
    g->scope = p.scope;
    Type* t = p.c.type(Kind::Generic, id);
    t->generic = g;
    g->binding = p.c.define(p.scope, id, Role::Type, t, routine ? generic_name(id->text()) : String());
    g->limit = p.c.binding_limit();
    return g;
}

static bool proc_directive(StringView word) {
    return word == "near" || word == "far" || convention(word) != Convention::Default;
}

// Skip the generic type without binding names. Ignore internal semicolons.
static void skip_type(Parser& p) {
    At start = p.pos;
    for (int depth = 0, parens = 0;; ++p.pos) {
        if (p.done()) error(*start, "unterminated generic type");
        bool nested = depth || parens;
        if (!nested && p.is(";")) {
            // A calling convention can follow a procedural type's semicolon.
            if (!proc_directive(p.peek(1)) || p.peek(2) != ";") return;
            continue;
        }
        if (p.is("(") || p.is("[")) ++parens;
        else if (p.is(")") || p.is("]")) --parens;
        else if (p.is("end")) {
            if (!--depth && !parens) {
                ++p.pos;
                return;
            }
        } else if (p.is("record")) ++depth;
        else if (p.is("object") || p.is("class") || p.is("interface")) {
            StringView before = p.pos == start ? StringView("=") : StringView(p.pos[-1].text());
            if (before != "=" && before != ">=" && before != "packed" && before != "bitpacked" && before != ":") continue;
            if (p.peek(1) == "of" || p.peek(1) == ";") continue;
            // "class(TBase);" declares a descendant without a body.
            if (p.peek(1) == "(") {
                At q = p.pos + 1;
                int level = 0;
                do {
                    if (q->text() == "(") ++level;
                    if (q->text() == ")") --level;
                    ++q;
                } while (level && q->kind != TK::End);
                if (q->text() == ";") continue;
            }
            ++depth;
        }
    }
}

// A cycle between procedure aliases must pass through a forward pointer.
// Check only its resolved target, after all pointers in the section are bound.
static bool recursive_proc(Type* target) {
    UnorderedSet<Type*> seen;
    auto visit = [&](auto& self, Type* type) -> bool {
        Type* dep = type->proc_dependency();
        if (!dep || dep->recursive_proc) return false;
        if (!seen.insert(dep).second) return dep == target;
        if (self(self, dep->result)) return true;
        for (auto& p : dep->params) if (self(self, p.type)) return true;
        return false;
    };
    return visit(visit, target);
}

void type_section(Parser& p, bool member) {
    auto begins = [&]() { return p.peek(1) == "=" || p.peek(1) == "<" || (!p.pos->mode.delphi && p.is("generic")); };
    auto more = [&]() { return more_declarations(p) || (!member && p.is("[")); };
    if (!more() || (member && !begins())) p.fail("expected type declaration");
    usize first = p.c.types.size();
    Vec<Pair<Type*, Scope*>> pending;
    auto* outer = p.pending_pointers;
    p.pending_pointers = &pending;
    while (more()) {
        if (member && !begins()) break;
        Vec<String> attrs;
        if (p.is("[")) attrs = attributes(p);
        bool generic_keyword = !p.pos->mode.delphi && p.take("generic");
        At id = p.ident();
        if (generic_keyword || p.is("<")) {
            if (!attrs.empty()) error(*id, "attributes on generic types are unsupported");
            if (!generic_keyword && !id->mode.delphi) error(*id, "generic declaration requires generic");
            auto parameters = p.generic_parameters();
            for (const auto& parameter : parameters)
                if (parameter.at->text() == id->text()) error(*parameter.at, "generic parameter duplicates the type name");
            if (!p.take(">=")) p.expect("=");
            At start = p.pos;
            skip_type(p);
            // Specializations need the semicolon in "class;" and "class(TBase);".
            Range body{start, p.pos + p.is(";")};
            Generic* g = nullptr;
            for (auto* s = p.scope->local(id->text()); s; s = s->overload)
                if (s->role == Role::Type && s->type->kind == Kind::Generic && s->type->generic->forward &&
                    s->type->generic->parameters.size() == parameters.size()) g = s->type->generic;
            if (g) {
                if (g->body.begin->text() != start->text()) error(*id, "type differs from its forward declaration", g->at, "forward declaration");
                bool same = true;
                for (usize i = 0; same && i < parameters.size(); ++i) {
                    const auto &x = parameters[i], &y = g->parameters[i];
                    same = x.at->text() == y.at->text() && x.constant == y.constant &&
                           x.constraint.end - x.constraint.begin == y.constraint.end - y.constraint.begin;
                    for (At m = x.constraint.begin, n = y.constraint.begin; same && m < x.constraint.end; ++m, ++n)
                        same = m->text() == n->text();
                }
                if (!same) error(*id, "generic parameters differ from the forward declaration", g->at, "forward declaration");
                g->at = g->binding->at = id;
                g->limit = ++p.c.declaration_order;
                g->parameters = std::move(parameters);
                g->body = body;
                g->forward = false;
                p.c.complete_forward(g);
            } else {
                g = new_generic(p, id, std::move(parameters));
                g->body = body;
                g->forward = p.pos == start + 1 && (start->text() == "class" || start->text() == "interface");
            }
            end_type(p, g->binding);
            continue;
        }
        p.expect("=");
        // Hide imported and enclosing aliases immediately. Resolve forward
        // pointer targets at the end of the type section.
        Symbol* binding = p.scope->local(id->text());
        if (binding && binding->role == Role::Type) binding = binding->type_variant(false);
        if (!binding || binding->type->kind == Kind::Generic)
            binding = p.c.define(p.scope, id, Role::Type, p.b.pending_type);
        usize known = p.c.types.size();
        Type* t = p.parse_type(id);
        for (usize i = known; i < p.c.types.size() && !t->declared; ++i)
            if (p.c.types[i].get() == t) t->declared = id;
        if (binding->at != id)
            error(*id, "duplicate identifier '" + id->spelling() + "'", binding->at, "previous declaration here");
        binding->type = t;
        if (!attrs.empty()) {
            if (t->at != id || (t->kind != Kind::Class && t->kind != Kind::Record) || !t->members)
                error(*id, "attributes require a class or record declaration");
            p.c.attributes.emplace(id, std::move(attrs));
        }
        // Do not overwrite an aliased type's identity.
        if (t->at == id && t->name.empty()) t->name = id->text();
        end_type(p, binding);
    }
    p.pending_pointers = outer;
    // A later local declaration of T takes precedence over an imported T in ^T.
    bool changed = false;
    Vec<Type*> callbacks;
    for (auto& [ptr, scope] : pending) {
        Type* target = visible_type(scope, ptr->at, p.binding_limit);
        if (!target) {
            Independent report(p.c);
            error(*ptr->at, "unknown pointer target '" + ptr->at->spelling() + "'");
        }
        if (target->kind == Kind::Generic)
            error(*ptr->at, "generic type requires type arguments", target->at, "generic declared here");
        if (ptr->kind == Kind::ClassRef) {
            if (target->kind != Kind::Class) error(*ptr->at, "expected a class type");
            if (!target->meta) target->meta = ptr;
        }
        if (ptr->base != target && target->kind == Kind::Proc) callbacks.push_back(target);
        changed |= ptr->base != target;
        ptr->base = target;
    }
    for (usize i = first; i < p.c.types.size(); ++i) {
        Type* t = p.c.types[i].get();
        if ((t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members && t->at->mode.delphi)
            error(*t->at, "incomplete type '" + t->at->spelling() + "'");
        if (changed) refresh_reference(t, pending.front().first->at);
    }
    for (auto* t : callbacks) {
        if (t->recursive_proc || !recursive_proc(t)) continue;
        if (t->reference) error(*t->at, "recursive function references are unsupported");
        t->recursive_proc = true;
    }
}

// ObjFPC allows intervening declaration sections. Complete forward classes
// in the original scope before leaving the interface section.
void complete_types(Scope* scope) {
    for (const auto& [name, sym] : scope->names) {
        Type* t = sym->type;
        if (sym->role == Role::Type && (t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members)
            error(*t->at, "incomplete type '" + t->at->spelling() + "'");
    }
}

// Hint directives document a declaration without changing its meaning.
bool hint(Parser& p, Symbol* binding) {
    if (p.take("deprecated")) {
        if (p.pos->kind == TK::Text) ++p.pos;
        if (binding) binding->deprecated = p.pos - 1;
        return true;
    }
    return p.take("platform") || p.take("experimental") || p.take("unimplemented") || p.take("library");
}

// Allocate class variables and typed constants once per type in the declaring unit.
void static_storage(Parser& p, Symbol* sym) {
    if (p.c.groups) return p.c.late_variables.push_back(sym);
    Scope* unit = sym->scope;
    while (unit != unit->module->impl && unit != unit->module->exports) unit = unit->parent;
    unit->vars.push_back(sym);
}

static Type* ordinal_type(Parser& p, Kind k, At at, __int128 lo, __int128 hi, int width) {
    if (hi < lo || (lo < 0 && hi > INT64_MAX)) error(*at, "invalid ordinal range");
    bool uns = lo >= 0;
    if (lo < INT32_MIN || hi > (uns ? i64(UINT32_MAX) : i64(INT32_MAX))) width = 8;
    else if (lo < INT16_MIN || hi > (uns ? UINT16_MAX : INT16_MAX)) width = max(width, 4);
    else if (lo < INT8_MIN || hi > (uns ? UINT8_MAX : INT8_MAX)) width = max(width, 2);
    Type* base = p.c.integer(width, uns);
    Type* result = p.c.type(k, at, base->cpp);
    result->base = base;
    result->low = i64(lo);
    result->high = i64(hi);
    result->bytes = width;
    result->uns = uns;
    return result;
}

static Type* enumeration(Parser& p, At id) {
    At start = p.expect("(");
    Scope* enclosing = p.scope;
    Scope* members = p.c.scope(enclosing);
    if (start->mode.scoped_enums) p.scope = members;
    // Unscoped enumerators belong to the enclosing block, even for nested types.
    Scope* names = p.scope;
    while (names->members()) names = names->parent;
    Vec<Symbol*> entries;
    i64 value = 0, lo = INT64_MAX, hi = INT64_MIN;
    do {
        At item = p.ident();
        if (p.take("=") || p.take(":=")) value = p.ordinal();
        // Bind ordinals immediately for use by later entries. Select storage
        // after determining the full range.
        Symbol* sym = p.c.define(names, item, Role::Const, p.b.i64);
        if (names != members) members->names[item->text()] = sym;
        sym->value = std::make_unique<Stored>(ordinal_value(p.b.i64, value, false));
        entries.push_back(sym);
        lo = min(lo, value);
        hi = max(hi, value);
        value = i64(u64(value) + 1);
    } while (p.take(",") && !p.is(")"));
    p.expect(")");
    p.scope = enclosing;
    Type* t = ordinal_type(p, Kind::Enum, id ? id : start, lo, hi, start->mode.enum_size);
    t->members = members;
    for (Symbol* entry : entries) {
        entry->type = t;
        *entry->value = ordinal_value(t, entry->value->value, false);
    }
    t->fields = std::move(entries);
    return t;
}

// In a type position, a qualified identifier can denote a type or the
// first bound of a subrange. Parenthesized expressions can also be bounds.
static bool range_start(Parser& p) {
    At at = p.pos;
    if (p.is("(")) {
        int depth = 0;
        do {
            if ((p.end && at >= p.end) || at->kind == TK::End) return false;
            if (at->kind == TK::Symbol && at->text() == "(") ++depth;
            if (at->kind == TK::Symbol && at->text() == ")") --depth;
            ++at;
        } while (depth);
    } else if (at->kind == TK::Id) {
        do {
            ++at;
            if ((p.end && at >= p.end) || at->text() != ".") break;
            ++at;
        } while ((!p.end || at < p.end) && at->kind == TK::Id);
    } else return p.is("+") || p.is("-") || at->kind == TK::Integer || at->kind == TK::Text;
    if (p.end && at >= p.end) return false;
    const String& op = at->text();
    if (p.generic_depth > 1 && at->kind == TK::Symbol && op == "shr") return false;
    return op == ".." || op == "(" || op == "+" || op == "-" || op == "*" || op == "div"
        || op == "mod" || op == "shl" || op == "shr" || op == "or" || op == "and" || op == "xor";
}

static void pack_array(Type* array) {
    array->packed = true;
    Type* item = array->base;
    if (!item->ordinal()) return;
    int bits = 1;
    if (item->kind != Kind::Bool) {
        if (item->uns) bits = max(1, std::bit_width(u64(item->high)));
        else bits += std::bit_width(u64(max(~item->low, item->high)));
    }
    if (bits == 8 * item->bytes) return;
    array->element_bits = bits;
    // FPC aligns a field by the widest access to a single element.
    // A three-bit element can span two bytes, a four-bit one cannot.
    int span = bits + 8 - min(8, bits & -bits);
    array->alignment = bits > 32 ? 8 : span > 16 ? 4 : span > 8 ? 2 : 1;
    array->refresh_cpp();
}

} // namespace decl

Type* Parser::parse_type(At named) {
    if (is("type") && peek(1) == "helper" && (peek(2) == "for" || peek(2) == "(")) {
        if (!pos->mode.type_helpers) fail("type helper requires modeswitch typehelpers");
        return decl::aggregate(*this, named, Kind::Helper, false);
    }
    bool distinct = is("type") && peek(1) != "of" && take("type");
    bool inquiry = is("type") && peek(1) == "of";
    bool packed = take("packed");
    bool bitpacked = peek(1) == "array" && take("bitpacked");
    At start = pos;
    if (take("^")) {
        Type* ptr = decl::reference_type(*this, false);
        ptr->pointer_math = start->mode.pointer_math;
        return ptr;
    }
    if (is("record") && peek(1) == "helper" && (peek(2) == "for" || peek(2) == "("))
        return decl::aggregate(*this, named, Kind::Helper, false);
    if (is("class") && peek(1) == "helper" && (peek(2) == "for" || peek(2) == "("))
        return decl::aggregate(*this, named, Kind::Helper, false);
    if (is("record") || is("object")) return decl::aggregate(*this, named, Kind::Record, packed);
    if (is("class") && peek(1) == "of") {
        pos += 2;
        return decl::reference_type(*this, true);
    }
    if (is("class") || is("objcclass")) return decl::aggregate(*this, named, Kind::Class, packed);
    if (is("interface")) return decl::aggregate(*this, named, Kind::Interface, packed);
    if (is("(") && !decl::range_start(*this)) return decl::enumeration(*this, named);
    if (take("array")) {
        if (!take("[")) {
            if (bitpacked) error(*start, "dynamic arrays cannot be bitpacked");
            expect("of");
            Type* base = take("const") ? b.vararg : parse_type();
            return c.array(Kind::Dynamic, base, 0, -1, named);
        }
        Vec<Type*> bounds;
        do {
            Type* index = parse_type();
            if (!index->ordinal()) error(*start, "expected ordinal array index");
            bounds.push_back(index);
        } while (take(","));
        expect("]");
        expect("of");
        Type* value = parse_type();
        for (usize i = bounds.size(); i; --i) {
            value = c.array(Kind::Array, value, bounds[i-1]->low, bounds[i-1]->high);
            if (bitpacked) decl::pack_array(value);
            value->index = bounds[i-1];
            value->at = named ? named : start;
        }
        return value;
    }
    if (is("file") && peek(1) == "of") {
        pos += 2;
        Type* t = c.type(Kind::BinaryFile, named, b.binary_file->cpp);
        if (!named) t->at = start;
        t->bytes = b.binary_file->bytes;
        t->base = decl::stored(parse_type(), start);
        return t;
    }
    if (take("set")) {
        expect("of");
        Type* index = parse_type();
        if (!index->ordinal()) error(*start, "expected ordinal set element");
        return c.set_type(index, index->low, index->high, start);
    }
    bool reference = pos->mode.references && is("reference") && peek(1) == "to" && take("reference") && take("to");
    if (is("procedure") || is("function")) {
        Type* t = c.type(Kind::Proc, named ? named : start);
        t->reference = reference;
        bool function = next()->text() == "function";
        if (take("(")) t->params = parameters();
        t->result = b.nothing;
        if (function) {
            expect(":");
            t->result = decl::signature_type(*this, true);
        }
        if (!reference && take("of")) {
            expect("object");
            t->of_object = true;
        }
        if (!reference && !t->of_object && pos->mode.nested_procvars && is("is") && peek(1) == "nested") {
            pos += 2;
            t->nested = true;
        }
        // Near and far do not affect the calling convention on flat targets.
        for (;;) {
            if (is(";") && decl::proc_directive(peek(1)) && peek(2) != ":") ++pos;
            if (take("near") || take("far")) continue;
            if (decl::convention(peek()) == Convention::Default) break;
            t->convention = decl::convention(next()->text());
        }
        return t;
    }
    if (is("string") && (peek(1) == "[" || !pos->mode.long_strings)) {
        ++pos;
        i64 cap = 255;
        if (take("[")) {
            cap = ordinal();
            expect("]");
            if (cap < 0 || cap > 255) error(*start, "shortstring length outside 0..255");
        }
        if (cap == 255 && !distinct) return b.shortstr;
        Type* t = c.type(Kind::ShortString, named ? named : start, "PsShort<" + std::to_string(cap) + ">");
        t->base = b.ch;
        t->bytes = int(cap + 1);
        t->high = cap;
        return t;
    }
    if (inquiry || !decl::range_start(*this)) {
        if (pos->kind != TK::Id) fail("expected type");
        Type* base;
        if (inquiry) {
            if (!pos->mode.type_inquiry) fail("type of requires modeswitch typeinquiry");
            pos += 2;
            Expr operand = postfix(primary(), nullptr, Designator::TypeOf);
            if (operand.type == b.pending_type) error(*start, "type of refers to an incomplete declaration");
            if (operand.is_type || operand.type == b.nothing || operand.type == b.nil || operand.type == b.untyped)
                error(*start, "expected a typed expression");
            base = operand.type;
        } else base = decl::lookup_type(*this);
        // A strong alias keeps its representation but has its own identity
        // for overloads, generic instances and RTTI.
        if (!distinct || !named || !(base->ordinal() || base->real() || base->str() || base->array())) return base;
        Type* t = c.type(base->kind, named, base->cpp);
        String tag = t->tag;
        *t = *base;
        t->alias_of = base;
        t->module = c.active_module;
        t->tag = std::move(tag);
        t->at = named;
        t->name = named->text();
        return t;
    }
    Expr low = expression();
    expect("..");
    Expr high = expression();
    if (!low.constant || !high.constant || !compatible_ordinal(low.type, high.type))
        error(*start, "expected compatible ordinal constants");
    if (low.type->kind == Kind::Int)
        return decl::ordinal_type(*this, Kind::Int, named ? named : start,
                                  low.type->wide_ordinal(low.value), high.type->wide_ordinal(high.value), 1);
    if (low.value > high.value) error(*start, "invalid ordinal range");
    Type* base = low.type->bytes >= high.type->bytes ? low.type : high.type;
    Type* t = c.type(base->kind, named ? named : start, base->cpp);
    t->base = base;
    t->low = low.value;
    t->high = high.value;
    t->bytes = base->bytes;
    t->wide = base->wide;
    t->uns = base->uns;
    t->members = base->members;
    t->fields = base->fields;
    return t;
}

namespace decl {

// A section inside a class also ends at a visibility or member keyword.
static bool more_members(Parser& p, bool member) {
    if (!more_declarations(p)) return false;
    return !member || !(visibility(p) || p.is("property") || p.is("case"));
}

static String initializer(Parser& p, Type* t) {
    NodeScope nodes; // large tables have a node for every element
    return cpp::text(p.scheduled(cpp::assigned(p.initialize(t).code)));
}

void constants(Parser& p, bool member, bool resource) {
    if (resource && p.proc) p.fail("resource strings must be global");
    if (!more_members(p, member)) p.fail("expected constant declaration");
    while (more_members(p, member)) {
        if (member && p.peek(1) != "=" && p.peek(1) != ":") break;
        At id = p.ident();
        Type* t = resource ? p.b.str : p.take(":") ? p.parse_type() : nullptr;
        p.expect("=");
        if (t) {
            if (t->defining) error(*id, "incomplete type '" + display_type(t) + "'");
            Symbol* sym = p.c.define(p.scope, id, Role::Const, t);
            sym->typed_const = true;
            sym->readonly = resource || !id->mode.writable_const;
            if (resource) p.scope->module->resource_strings.push_back(sym);
            if (p.is(";")) p.fail("expected constant initializer");
            sym->init = initializer(p, t);
            if (member) static_storage(p, sym);
        } else {
            Expr value = p.constant_value();
            if (value.type == p.b.set && value.set_base(p.b.set) == p.b.untyped)
                error(*value.origin, "set constant requires compatible ordinal elements");
            Symbol* sym = p.c.define(p.scope, id, Role::Const, value.type);
            sym->value = std::make_unique<Stored>(std::move(value));
        }
        while (hint(p)) {}
        p.expect(";");
    }
}

void variables(Parser& p, bool threadvar, bool member) {
    if (threadvar && p.proc) error(*p.pos, "thread variables must be global");
    if (!more_members(p, member)) p.fail("expected variable declaration");
    while (more_members(p, member)) {
        Vec<At> ids = names(p);
        p.expect(":");
        // Reserve all names before binding the type and array bounds. Bind
        // the initializer after completing the type.
        usize first = p.scope->vars.size();
        Symbol* sym = nullptr;
        for (At id : ids) {
            sym = p.c.define(p.scope, id, Role::Var, p.b.pending_type);
            sym->threadvar = threadvar;
            sym->referenced = member;
        }
        At at = p.pos;
        Type* t = stored(p.parse_type(), at);
        for (usize i = 0; i < ids.size(); ++i) {
            p.scope->vars[first + i]->type = t;
            if (member) static_storage(p, p.scope->vars[first + i]);
        }
        while (hint(p)) {}
        if (p.take("=")) {
            if (threadvar) error(*ids.front(), "cannot initialize a thread variable");
            if (ids.size() != 1) error(*ids[1], "only one variable can have an initializer");
            sym->init = initializer(p, t);
        } else if (!member && p.take("absolute")) {
            if (ids.size() != 1) error(*ids[1], "absolute requires a single variable");
            At target = p.pos;
            Expr e = p.expression();
            if (e.storage == sym) error(*target, "absolute variable cannot refer to itself");
            Code address = nullptr;
            if (e.lvalue && e.storage) address = cpp::address(e.type, e.code);
            else if (e.constant && e.type->kind == Kind::Int) address = cpp::cast("uintptr_t", e.code);
            else error(*target, "expected a fixed storage location for absolute");
            sym->absolute = true;
            sym->absolute_target = e.storage;
            if (e.storage) e.storage->exposed = true;
            sym->cpp = cpp::text(p.scheduled(cpp::at(cpp::prefix('*', cpp::pointer_cast(t, address)), Level::Primary)));
        }
        while (hint(p)) {}
        p.expect(";");
        if (member) continue;
        if (p.take("cvar")) p.expect(";");
        if (p.take("external")) {
            if (ids.size() != 1 || p.proc || !sym->init.empty() || sym->absolute) p.fail("invalid external variable");
            external(p, ids.front(), sym->external_name, sym->library);
            p.expect(";");
        }
    }
}

} // namespace decl

void Parser::declarations(bool interface_only) {
    while (!done()) {
        settle();
        if (done() || take(";")) continue;
        if (take("type")) {
            decl::type_section(*this);
        } else if (is("const") || is("resourcestring")) {
            decl::constants(*this, false, next()->text() == "resourcestring");
        } else if (is("var") || is("threadvar")) {
            bool threadvar = next()->text() == "threadvar";
            decl::variables(*this, threadvar, false);
        } else if (take("label")) {
            do {
                At id = pos->kind == TK::Integer ? next() : ident();
                c.define(scope, id, Role::Label, b.nothing);
            } while (take(","));
            expect(";");
        } else if (decl::routine_keyword(peek()) || is("class") || (!pos->mode.delphi && is("generic"))) {
            bool class_method = take("class");
            if (!decl::routine_keyword(peek()) && !is("generic")) fail("expected method");
            parse_routine(interface_only, nullptr, class_method);
        } else break;
    }
    decl::complete_types(scope);
}

} // namespace Ftl::Pascal
