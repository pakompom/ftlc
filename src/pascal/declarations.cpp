// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

namespace decl {

static bool routine_keyword(StringView word) {
    return word == "procedure" || word == "function" || word == "constructor" || word == "destructor";
}

static Convention convention(StringView word) {
    if (word == "cdecl") return Convention::Cdecl;
    if (word == "stdcall") return Convention::Stdcall;
    if (word == "register") return Convention::Register;
    if (word == "pascal") return Convention::Pascal;
    if (word == "safecall") return Convention::Safecall;
    if (word == "cppdecl") return Convention::Cppdecl;
    if (word == "syscall") return Convention::Syscall;
    return Convention::Default;
}

static bool section_end(const Token& t) {
    if (t.kind != TK::Id) return true;
    if (t.escaped) return false;
    const String& w = t.text();
    return w == "type" || w == "const" || w == "var" || w == "threadvar" || w == "resourcestring"
        || w == "label" || w == "begin" || w == "end" || w == "implementation" || w == "initialization"
        || w == "finalization" || w == "class" || w == "asm" || routine_keyword(w);
}

static Vec<At> names(Parser& p) {
    Vec<At> result;
    do result.push_back(p.ident()); while (p.take(","));
    return result;
}

static String path(Parser& p) {
    String result = p.ident()->text();
    while (p.take(".")) result += "." + p.ident()->text();
    return result;
}

static bool assertion(Parser& p) {
    if (p.done() || p.pos->kind != TK::Assert) return false;
    p.c.assertions.push_back({p.scope, *p.next()});
    return true;
}

static bool more_declarations(Parser& p) {
    while (assertion(p)) {}
    return !p.done() && !section_end(*p.pos);
}

// Parameters and fields can shadow types of the same name. A type position
// searches for a type declaration, never an object field or parameter.
static Type* visible_type(Scope* scope, At id) {
    for (Scope* s = scope; s; s = s->parent) {
        Symbol* sym = s->lookup(id->text());
        if (!sym) break;
        if (sym->role == Role::Type) {
            scope->require_access(sym, id);
            return sym->type;
        }
    }
    return nullptr;
}

static Type* lookup_type(Parser& p) {
    At id = p.ident();
    Type* t = visible_type(p.scope, id);
    if (!t && p.is(".")) {
        Scope* members = p.unit_qualifier(id);
        if (!members) error(*id, "unknown unit '" + id->spelling() + "'");
        id = p.ident();
        Symbol* sym = members->qualified(id->text());
        if (sym && sym->role == Role::Type) t = sym->type;
    }
    while (t && p.take(".")) {
        id = p.ident();
        Symbol* sym = t->member(id->text());
        if (!sym || sym->role != Role::Type) error(*id, "unknown nested type '" + id->spelling() + "'");
        p.scope->require_access(sym, id);
        t = sym->type;
    }
    if (t) return t;
    error(*id, "unknown type '" + id->spelling() + "'");
}

static Type* reference_type(Parser& p, bool metaclass) {
    if (p.pending_pointers && p.pos->kind == TK::Id && p.peek(1) != "."
        && !p.is("record") && !p.is("array") && !p.is("set") && !p.is("type")) {
        At id = p.ident();
        Type* base = visible_type(p.scope, id);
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

static void type_section(Parser& p, bool member = false) {
    if (!more_declarations(p) || (member && p.peek(1) != "=")) p.fail("expected type declaration");
    usize first = p.c.types.size();
    Vec<Pair<Type*, Scope*>> pending;
    auto* outer = p.pending_pointers;
    p.pending_pointers = &pending;
    while (more_declarations(p)) {
        if (member && p.peek(1) != "=") break;
        At id = p.ident();
        p.expect("=");
        Type* t = p.parse_type(id);
        // Do not overwrite an aliased type's identity.
        if (t->at == id && t->name.empty()) t->name = id->text();
        Symbol* old = p.scope->local(id->text());
        if (!old || old->at != id) p.c.define(p.scope, id, Role::Type, t);
        p.expect(";");
    }
    p.pending_pointers = outer;
    // An unqualified ^T in this section may refer to a later T even when
    // an imported type with the same spelling is already visible.
    bool changed = false;
    for (auto& [ptr, scope] : pending) {
        Type* target = visible_type(scope, ptr->at);
        if (!target) error(*ptr->at, "unknown pointer target '" + ptr->at->spelling() + "'");
        if (ptr->kind == Kind::ClassRef) {
            if (target->kind != Kind::Class) error(*ptr->at, "expected a class type");
            if (!target->meta) target->meta = ptr;
        }
        changed |= ptr->base != target;
        ptr->base = target;
    }
    for (usize i = first; i < p.c.types.size(); ++i) {
        Type* t = p.c.types[i].get();
        if ((t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members)
            error(*t->at, "incomplete type '" + t->at->spelling() + "'");
        if (changed) refresh_reference(t, pending.front().first->at);
    }
}

static void external(Parser& p, At id, String& name, String& library) {
    name = id->spelling();
    if (!p.is(";") && !p.is("name")) {
        Expr e = p.expression();
        if (!e.literal) p.fail("expected external library name");
        library = e.text;
    }
    if (p.take("name")) {
        Expr e = p.expression();
        if (!e.literal || e.text.empty()) p.fail("expected external symbol name");
        name = e.text;
    }
}

} // namespace decl

Range Parser::capture_body() {
    At start = expect("begin");
    int depth = 1;
    while (depth) {
        if (done()) error(*start, "unterminated begin block");
        if (is("begin") || is("case") || is("try") || is("asm")) ++depth;
        if (is("end")) --depth;
        ++pos;
    }
    return {start, pos};
}

Vec<Param> Parser::parameters(StringView close) {
    Vec<Param> result;
    if (take(close)) return result;
    do {
        Pass pass = Pass::Value;
        if (take("const")) pass = Pass::Const;
        else if (take("constref")) pass = Pass::ConstRef;
        else if (take("var")) pass = Pass::Var;
        else if (take("out")) pass = Pass::Out;
        Vec<At> ids = decl::names(*this);
        Type* t = b.untyped;
        if (take(":")) t = parse_type(nullptr, true);
        else if (pass == Pass::Value) fail("expected type for parameter");
        const DefaultArgument* def = nullptr;
        if (take("=")) {
            if (ids.size() != 1) error(*ids[1], "only one parameter can have a default in each group");
            if (pass == Pass::Var || pass == Pass::Out)
                error(*ids.front(), "a var or out parameter cannot have a default value");
            if (t->kind == Kind::Record || t->kind == Kind::Array || t->kind == Kind::Open || t == b.untyped)
                error(*ids.front(), "parameter type does not allow a default value");
            if (is(";") || is(close)) fail("missing default parameter value");
            // Resolve names in the declaration's lexical scope, including
            // for a routine that never has an omitted argument at a call.
            auto arg = std::make_unique<DefaultArgument>();
            arg->source = constant_value();
            arg->value = convert(arg->source, t);
            c.default_values.push_back(std::move(arg));
            def = c.default_values.back().get();
        } else if (!result.empty() && result.back().def)
            error(*ids.front(), "expected a default value after a parameter with a default");
        for (At id : ids) {
            for (const Param& prior : result)
                if (id->text() == prior.name)
                    error(*id, "duplicate identifier '" + id->spelling() + "'", prior.at, "previous parameter declaration");
            result.push_back({id, id->text(), t, pass, def});
        }
    } while (take(";"));
    expect(close);
    return result;
}

void Parser::parse_routine(bool header, Type* owner, bool class_method) {
    At keyword = next();
    if (!owner && pos->kind == TK::Id && peek(1) == ".") {
        At id = ident();
        Symbol* sym = scope->lookup(id->text());
        if (!sym || sym->role != Role::Type || !sym->type->members)
            error(*id, "unknown method owner '" + id->spelling() + "'");
        owner = sym->type;
        expect(".");
    }
    Routine* r = c.routine(ident());
    r->name = r->at->text();
    r->owner = owner;
    r->class_method = class_method;
    r->constructor = keyword->text() == "constructor";
    r->destructor = keyword->text() == "destructor";
    r->nested = proc != nullptr;
    Scope* enclosing = scope;
    if (owner && !header) {
        // The implementation may repeat a signature using nested type names.
        scope = c.scope(enclosing);
        scope->owner = owner;
    }
    if (take("(")) r->params = parameters();
    r->result = b.nothing;
    if (keyword->text() == "function" && take(":")) r->result = parse_type();
    scope = enclosing;
    expect(";");
    for (;;) {
        if (take("virtual") || take("dynamic")) r->is_virtual = true;
        else if (take("override")) r->is_override = r->is_virtual = true;
        else if (take("abstract")) r->abstract = true;
        else if (take("static")) r->is_static = true;
        else if (take("overload")) r->is_overload = true;
        else if (take("forward")) r->forward = true;
        else if (is("inline")) r->inline_hint = next()->mode.inlining;
        else if (take("noinline")) r->no_inline = true;
        else if (take("noreturn")) r->no_return = true;
        else if (take("varargs")) r->varargs = true;
        else if (take("external")) {
            r->external = true;
            decl::external(*this, r->at, r->external_name, r->library);
        } else if (owner && !owner->objc_name.empty() && take("message")) {
            if (pos->kind != TK::Text) fail("expected Objective-C selector");
            r->external_name = next()->text();
            r->external = true;
        } else if (decl::convention(peek()) != Convention::Default) {
            r->convention = decl::convention(next()->text());
        } else if (take("reintroduce") || take("final") || take("platform")) {
            // These directives do not change the calling sequence.
        } else if (take("deprecated")) {
            if (pos->kind == TK::Text) ++pos;
        } else break;
        expect(";");
    }
    if (r->no_return && (r->constructor || r->destructor || r->is_virtual || r->abstract ||
                         (owner && owner->kind == Kind::Interface)))
        error(*r->at, "noreturn is not allowed on constructors, destructors or virtual methods");
    bool prototype = header || r->forward || r->external || r->abstract;
    r = c.declare(scope, r, prototype);
    if (keyword->text() == "function" && r->result == b.nothing) error(*keyword, "missing function result type");
    if (prototype) return;
    Parser body(c, r->scope, pos, end);
    body.declarations();
    r->body = body.capture_body();
    pos = body.pos;
    expect(";");
}

namespace decl {

static void field_group(Parser& p, Type* t, int arm, StringView terminator) {
    if (p.pos->mode.record_composition && p.peek(1) != ":" && p.peek(1) != "," && p.take("contains")) {
        if (t->kind != Kind::Record) p.fail("composition requires a record");
        At site = p.pos;
        Symbol* child;
        if (p.peek(1) != ":" && p.take("alias")) {
            child = t->members->local(p.ident()->text());
            if (!child || child->role != Role::Field || child->composed)
                error(*site, "expected an existing field for record composition");
        } else {
            At id = nullptr;
            if (p.peek(1) == ":") {
                id = p.ident();
                p.expect(":");
            }
            Type* nested = p.parse_type();
            child = p.c.define(t->members, id, Role::Field, nested, id ? String() : p.fresh("$"));
            child->variant = arm;
            t->fields.push_back(child);
        }
        Type* nested = child->type;
        if (nested->kind != Kind::Record || nested == t) error(*site, "expected a nested record");
        // Only the container contributes storage. Lookup follows the field
        // each time to preserve the correct Self for methods and properties.
        for (const auto& entry : nested->members->names) {
            Symbol* member = entry.second;
            if (member->role != Role::Field && member->role != Role::Routine && member->role != Role::Property) continue;
            if (member->name[0] == '$') continue;
            if (t->members->local(member->name)) error(*site, "duplicate composed member '" + member->name + "'");
            Symbol* alias = p.c.define(t->members, site, member->role, member->type, member->name);
            alias->composed = child;
            alias->routine = member->routine;
            alias->cpp = child->cpp + "." + member->cpp;
        }
        if (!p.is(terminator)) p.expect(";");
        return;
    }
    Vec<At> ids = names(p);
    p.expect(":");
    Type* field = p.parse_type();
    for (At id : ids) {
        Symbol* sym = p.c.define(t->members, id, Role::Field, field);
        sym->variant = arm;
        t->fields.push_back(sym);
    }
    if (!p.is(terminator)) p.expect(";");
}

static void variant_fields(Parser& p, Type* t) {
    At tag = nullptr;
    if (p.peek(1) == ":") {
        tag = p.ident();
        p.expect(":");
    }
    Type* selector = p.parse_type();
    if (!selector->ordinal()) p.fail("expected ordinal variant selector");
    if (tag) t->fields.push_back(p.c.define(t->members, tag, Role::Field, selector));
    p.expect("of");
    int arm = 0;
    do {
        do {
            p.ordinal();
            if (p.take("..")) p.ordinal();
        } while (p.take(","));
        p.expect(":");
        p.expect("(");
        while (!p.take(")")) {
            if (p.is("case")) p.fail("nested variant records are unsupported");
            field_group(p, t, arm, ")");
        }
        ++arm;
    } while (p.take(";") && !p.is("end"));
}

static void property(Parser& p, Type* t) {
    At id = p.ident();
    Vec<Param> indices;
    if (p.take("[")) indices = p.parameters("]");
    p.expect(":");
    Type* type = p.parse_type();
    Symbol* prop = p.c.define(t->members, id, Role::Property, type);
    prop->indices = std::move(indices);
    auto accessor = [&]() {
        Symbol* sym = t->members->local(p.pos->text());
        if (sym && sym->composed) p.fail("property accessor must name the containing field explicitly");
        return path(p);
    };
    if (p.take("read")) prop->reader = accessor();
    if (p.take("write")) prop->writer = accessor();
    if (prop->reader.empty() && prop->writer.empty()) p.fail("expected property accessor");
    p.expect(";");
    if (p.take("default")) {
        prop->default_property = true;
        t->default_prop = prop;
        p.expect(";");
    }
}

static String interface_guid(At id) {
    String guid = fold(id->text());
    bool valid = id->kind == TK::Text && guid.size() == 38 && guid.front() == '{' && guid.back() == '}';
    for (usize i = 1; valid && i < 37; ++i) {
        char c = guid[i];
        if (i == 9 || i == 14 || i == 19 || i == 24) valid = c == '-';
        else valid = ('0' <= c && c <= '9') || ('a' <= c && c <= 'f');
    }
    if (!valid) error(*id, "expected interface GUID of the form '{xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}'");
    return guid;
}

static Type* aggregate(Parser& p, At named, Kind k, bool packed) {
    At keyword = p.next();
    At id = named ? named : keyword;
    Type* type = nullptr;
    if (named) {
        Symbol* old = p.scope->local(named->text());
        if (old && old->role == Role::Type && old->type->kind == k && !old->type->members
            && k != Kind::Record && !p.is(";")) {
            type = old->type;
            old->at = id;
            type->at = id;
        }
    }
    if (!type) {
        type = p.c.type(k, id);
        if (named) {
            type->name = named->text();
            p.c.define(p.scope, named, Role::Type, type);
        }
    }
    type->packed = packed;
    type->alignment = packed ? 1 : keyword->mode.alignment;
    if ((k == Kind::Class || k == Kind::Interface) && p.is(";")) return type;
    type->members = p.c.scope(p.scope);
    type->members->owner = type;
    if (k == Kind::Helper) {
        p.expect("helper");
        p.expect("for");
        type->base = lookup_type(p);
        Kind target = type->base->kind;
        if (target == Kind::Helper || target == Kind::ClassRef || target == Kind::Forward)
            error(*id, "type '" + display_type(type->base) + "' cannot be extended by a helper");
        if (keyword->text() == "record" && (target == Kind::Class || target == Kind::Interface))
            error(*id, "invalid target for a record helper");
        type->base->has_helpers = true;
        p.scope->helpers.push_back(type);
    }
    if (k == Kind::Class) type->base = p.b.object;
    if (k == Kind::Interface) {
        if (auto* root = p.c.system.local("iinterface")) type->base = root->type;
    }
    if (keyword->text() == "objcclass") {
        p.expect("external");
        type->objc_name = id->spelling();
        if (p.take("name")) {
            if (p.pos->kind != TK::Text) p.fail("expected Objective-C class name");
            type->objc_name = p.next()->text();
        }
    }
    if (k == Kind::Class || k == Kind::Interface) {
        p.take("abstract");
        if (p.take("(")) {
            Type* parent = lookup_type(p);
            if (parent->kind != k && !(k == Kind::Class && parent->kind == Kind::Interface))
                error(*id, "invalid ancestor type");
            for (Type* t = parent; t; t = t->base)
                if (t == type) error(*id, "circular inheritance");
            if (k == Kind::Class && parent->kind == Kind::Interface) type->interfaces.push_back(parent);
            else type->base = parent;
            while (p.take(",")) type->interfaces.push_back(lookup_type(p));
            p.expect(")");
            // "class(TBase);" defines a fieldless subclass. "class;" is a forward declaration.
            if (p.is(";")) return type;
        }
        if (k == Kind::Interface && p.take("[")) {
            type->guid = interface_guid(p.next());
            p.expect("]");
        }
    }
    Scope* enclosing = p.scope;
    p.scope = type->members;
    while (!p.take("end")) {
        if (assertion(p) || p.take(";")) continue;
        bool strict = (p.peek(1) == "private" || p.peek(1) == "protected") && p.take("strict");
        if (p.is("public") || p.is("private") || p.is("protected") || p.is("published")) {
            p.scope->strict_private = strict && p.is("private");
            ++p.pos;
            continue;
        }
        if (p.take("type")) {
            type_section(p, true);
            continue;
        }
        if (p.take("case")) {
            if (k == Kind::Helper) p.fail("a record helper cannot add fields");
            variant_fields(p, type);
            p.expect("end");
            break;
        }
        if (p.take("property")) {
            property(p, type);
            continue;
        }
        bool class_method = p.take("class");
        if (routine_keyword(p.peek())) p.parse_routine(true, type, class_method);
        else if (class_method) p.fail("expected class method");
        else if (k == Kind::Helper) p.fail("a record helper cannot add fields");
        else field_group(p, type, -1, "end");
    }
    p.scope = enclosing;
    return type;
}

static Type* ordinal_type(Parser& p, Kind k, At at, i64 lo, i64 hi, int width) {
    if (hi < lo) error(*at, "invalid ordinal range");
    bool uns = lo >= 0;
    if (lo < INT32_MIN || hi > (uns ? i64(UINT32_MAX) : i64(INT32_MAX))) width = 8;
    else if (lo < INT16_MIN || hi > (uns ? UINT16_MAX : INT16_MAX)) width = max(width, 4);
    else if (lo < INT8_MIN || hi > (uns ? UINT8_MAX : INT8_MAX)) width = max(width, 2);
    Type* base = p.c.integer(width, uns);
    Type* result = p.c.type(k, at, base->cpp);
    result->base = base;
    result->low = lo;
    result->high = hi;
    result->bytes = width;
    result->uns = uns;
    return result;
}

static Type* enumeration(Parser& p, At id) {
    At start = p.expect("(");
    Scope* enclosing = p.scope;
    Scope* members = p.c.scope(enclosing);
    if (start->mode.scoped_enums) p.scope = members;
    Vec<Symbol*> entries;
    i64 value = 0, lo = INT64_MAX, hi = INT64_MIN;
    do {
        At item = p.ident();
        if (p.take("=") || p.take(":=")) value = p.ordinal();
        // Later entries can refer to earlier ordinals. The storage type
        // is only known once the whole range has been seen.
        Symbol* sym = p.c.define(p.scope, item, Role::Const, p.b.i64);
        if (p.scope != members) members->names[item->text()] = sym;
        sym->value = Expr(p.b.i64, std::to_string(value));
        sym->value.constant = sym->value.demand.constant = true;
        sym->value.value = value;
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
        entry->value = ordinal_value(t, entry->value.value, false);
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
    return op == ".." || op == "(" || op == "+" || op == "-" || op == "*" || op == "div"
        || op == "mod" || op == "shl" || op == "shr" || op == "or" || op == "and" || op == "xor";
}

} // namespace decl

Type* Parser::parse_type(At named, bool parameter) {
    if (is("type") && peek(1) == "helper" && peek(2) == "for") {
        if (!pos->mode.type_helpers) fail("type helper requires modeswitch typehelpers");
        return decl::aggregate(*this, named, Kind::Helper, false);
    }
    bool distinct = is("type") && peek(1) != "of" && take("type");
    bool inquiry = is("type") && peek(1) == "of";
    bool packed = take("packed");
    At start = pos;
    if (take("^")) return decl::reference_type(*this, false);
    if (is("record") && peek(1) == "helper" && peek(2) == "for")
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
            expect("of");
            Type* base = take("const") ? b.vararg : parse_type();
            return c.array(parameter ? Kind::Open : Kind::Dynamic, base);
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
            value->index = bounds[i-1];
            value->at = named ? named : start;
        }
        return value;
    }
    if (take("set")) {
        expect("of");
        Type* index = parse_type();
        if (!index->ordinal()) error(*start, "expected ordinal set element");
        return c.set_type(index, index->low, index->high, start);
    }
    if (is("procedure") || is("function")) {
        Type* t = c.type(Kind::Proc, named ? named : start);
        bool function = next()->text() == "function";
        if (take("(")) t->params = parameters();
        t->result = b.nothing;
        if (function) {
            expect(":");
            t->result = parse_type();
        }
        if (take("of")) {
            expect("object");
            t->of_object = true;
        }
        if (is(";") && decl::convention(peek(1)) != Convention::Default) ++pos;
        if (decl::convention(peek()) != Convention::Default) t->convention = decl::convention(next()->text());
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
        Type* t = c.type(Kind::ShortString, start, "PsShort<" + std::to_string(cap) + ">");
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
            Expr operand = postfix(primary(), nullptr, true);
            if (operand.is_type || operand.type == b.nothing || operand.type == b.nil || operand.type == b.untyped)
                error(*start, "expected a typed expression");
            base = operand.type;
        } else base = decl::lookup_type(*this);
        // A strong scalar alias has the same representation and arithmetic
        // behavior, but a separate Pascal type identity for RTTI and overloads.
        if (!distinct || !named || !(base->ordinal() || base->real() || base->str())) return base;
        Type* t = c.type(base->kind, named, base->cpp);
        String tag = t->tag;
        *t = *base;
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
        return decl::ordinal_type(*this, Kind::Int, named ? named : start, low.value, high.value, 1);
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

void Parser::declarations(bool interface_only) {
    while (!done()) {
        if (decl::assertion(*this) || take(";")) continue;
        if (take("type")) {
            decl::type_section(*this);
        } else if (take("const") || take("resourcestring")) {
            if (!decl::more_declarations(*this)) fail("expected constant declaration");
            while (decl::more_declarations(*this)) {
                At id = ident();
                Type* t = take(":") ? parse_type() : nullptr;
                expect("=");
                if (t) {
                    Symbol* sym = c.define(scope, id, Role::Const, t);
                    sym->typed_const = true;
                    sym->readonly = !id->mode.writable_const;
                    if (is(";")) fail("expected constant initializer");
                    sym->init = initialize(t).code;
                } else {
                    Expr value = constant_value();
                    if (value.type == b.set && value.set_base(b.set) == b.untyped)
                        error(*value.origin, "set constant requires compatible ordinal elements");
                    Symbol* sym = c.define(scope, id, Role::Const, value.type);
                    sym->value = std::move(value);
                }
                expect(";");
            }
        } else if (is("var") || is("threadvar")) {
            bool threadvar = next()->text() == "threadvar";
            if (threadvar && proc) error(*pos, "thread variables must be global");
            if (!decl::more_declarations(*this)) fail("expected variable declaration");
            while (decl::more_declarations(*this)) {
                Vec<At> ids = decl::names(*this);
                expect(":");
                Type* t = parse_type();
                // A declaration can refer to its own address or size, but
                // not to declarations later in this block.
                Symbol* sym = nullptr;
                for (At id : ids) {
                    sym = c.define(scope, id, Role::Var, t);
                    sym->threadvar = threadvar;
                }
                if (take("=")) {
                    if (threadvar) error(*ids.front(), "cannot initialize a thread variable");
                    if (ids.size() != 1) error(*ids[1], "only one variable can have an initializer");
                    sym->init = initialize(t).code;
                } else if (take("absolute")) {
                    if (ids.size() != 1) error(*ids[1], "absolute requires a single variable");
                    At target = pos;
                    Expr e = expression();
                    if (e.storage == sym) error(*target, "absolute variable cannot refer to itself");
                    String address;
                    if (e.lvalue && e.storage) address = "&(" + e.code + ")";
                    else if (e.constant && e.type->kind == Kind::Int) address = "(uintptr_t)(" + e.code + ")";
                    else error(*target, "expected a fixed storage location for absolute");
                    sym->absolute = true;
                    sym->cpp = "(*(" + t->cpp + "*)" + address + ")";
                }
                expect(";");
                if (take("cvar")) expect(";");
                if (take("external")) {
                    if (ids.size() != 1 || proc || !sym->init.empty() || sym->absolute) fail("invalid external variable");
                    decl::external(*this, ids.front(), sym->external_name, sym->library);
                    sym->cpp = sym->external_name;
                    expect(";");
                }
            }
        } else if (take("label")) {
            do {
                At id = pos->kind == TK::Integer ? next() : ident();
                c.define(scope, id, Role::Label, b.nothing);
            } while (take(","));
            expect(";");
        } else if (decl::routine_keyword(peek()) || is("class")) {
            bool class_method = take("class");
            if (!decl::routine_keyword(peek())) fail("expected method");
            parse_routine(interface_only, nullptr, class_method);
        } else break;
    }
}

} // namespace Ftl::Pascal
