// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

// Instantiation substitutes bound Pascal type identities. Names outside the
// parameter scope were resolved while parsing the declaration and are retained.
namespace generic {

struct Instance {
    Compiler& c;
    Generic* declaration;
    UnorderedMap<Type*, Type*> types;
    UnorderedMap<Scope*, Scope*> scopes;
    UnorderedMap<Symbol*, Symbol*> symbols;

    Scope* scope(Scope* source) {
        if (!source) return nullptr;
        if (auto found = scopes.find(source); found != scopes.end()) return found->second;
        if (source != declaration->scope && (!source->owner || source->owner->generic_owner != declaration))
            return source;
        auto* result = c.scope(scope(source->parent));
        scopes[source] = result;
        result->visibility = source->visibility;
        if (source->owner) result->owner = type(source->owner);
        for (auto& [name, member] : source->names) symbol(member, result);
        return result;
    }

    Symbol* symbol(Symbol* source, Scope* dest = nullptr) {
        if (!source) return nullptr;
        if (auto found = symbols.find(source); found != symbols.end()) return found->second;
        if (!dest) {
            dest = scope(source->scope);
            if (dest == source->scope) return source;
            if (auto found = symbols.find(source); found != symbols.end()) return found->second;
        }
        auto* result = c.define(dest, source->at, source->role, type(source->type), source->name);
        symbols[source] = result;
        result->visibility = source->visibility;
        result->variant = source->variant;
        result->default_property = source->default_property;
        result->indices = source->indices;
        for (auto& param : result->indices) param.type = type(param.type);
        if (source->fixed_index) result->fixed_index = std::make_unique<Expr>(*source->fixed_index);
        for (auto* field : source->reader) result->reader.push_back(symbol(field));
        for (auto* field : source->writer) result->writer.push_back(symbol(field));
        result->composed = symbol(source->composed);
        return result;
    }

    Type* type(Type* source) {
        if (!source) return nullptr;
        if (auto found = types.find(source); found != types.end()) return found->second;
        if (source->generic && source->kind != Kind::Generic) {
            Vec<Type*> arguments;
            for (auto* argument : source->arguments) arguments.push_back(type(argument));
            return c.specialize(source->generic, arguments, source->at);
        }
        if (source->generic_owner != declaration) return source;
        auto* result = c.type(source->kind, source->at);
        String tag = result->tag, cpp = result->cpp;
        *result = *source;
        result->module = c.active_module;
        result->tag = std::move(tag);
        result->generic_owner = c.generic_owner;
        if (source->kind == Kind::Record || source->kind == Kind::Class || source->kind == Kind::Proc)
            result->cpp = std::move(cpp);
        types[source] = result;
        result->base = type(source->base);
        result->index = type(source->index);
        result->meta = type(source->meta);
        result->result = type(source->result);
        for (auto& param : result->params) param.type = type(param.type);
        for (auto*& iface : result->interfaces) iface = type(iface);
        result->members = scope(source->members);
        result->fields.clear();
        for (auto* field : source->fields) result->fields.push_back(symbol(field));
        result->default_prop = symbol(source->default_prop);
        result->refresh_cpp();
        return result;
    }
};

} // namespace generic

Type* Compiler::specialize(Generic* declaration, const Vec<Type*>& arguments, At at) {
    if (arguments.size() != declaration->parameters.size())
        error(*at, "wrong number of generic type arguments", declaration->at, "generic declared here");
    if (!declaration->body) error(*at, "incomplete generic declaration");
    if (arguments == declaration->parameters) return declaration->body;
    for (const auto& instance : declaration->instances)
        if (instance.arguments == arguments) return instance.type;
    if (++specialization_depth > 64) error(*at, "generic specialization nesting exceeds 64");
    Generic* enclosing = generic_owner;
    generic_owner = nullptr;
    for (auto* argument : arguments)
        if (argument->generic_owner) generic_owner = argument->generic_owner;
    generic::Instance instance{*this, declaration};
    for (usize i = 0; i < arguments.size(); ++i) instance.types[declaration->parameters[i]] = arguments[i];
    Type* result = instance.type(declaration->body);
    generic_owner = enclosing;
    --specialization_depth;
    // An alias may simply return an argument or a previously declared type.
    // Only a new type belongs to this specialization's identity.
    if (auto found = instance.types.find(declaration->body); found != instance.types.end() &&
        declaration->body->kind != Kind::Parameter) {
        result->generic = declaration;
        result->arguments = arguments;
    }
    declaration->instances.push_back({arguments, result});
    if (prepared_types && !specialization_depth && !generic_owner) prepare_types();
    return result;
}

Type* Parser::specialization(Type* type, At at, bool explicit_specialize) {
    Generic* declaration = type->kind == Kind::Generic ? type->generic :
        type->generic_owner && type->generic_owner->body == type && is("<") ? type->generic_owner : nullptr;
    if (!declaration) {
        if (explicit_specialize || is("<")) error(*at, "type is not generic");
        return type;
    }
    if (!explicit_specialize && !at->mode.delphi)
        error(*at, "generic type requires specialize");
    if (!take("<")) error(*at, "generic type requires type arguments");
    ++generic_depth;
    Vec<Type*> arguments;
    if (!is(">")) do arguments.push_back(parse_type()); while (!pending_angle && take(","));
    // The scanner treats >> as a shift. Inside nested argument lists it
    // closes two lists, unlike the spelled-out operator SHR.
    if (pending_angle) pending_angle = false;
    else if (generic_depth > 1 && pos->kind == TK::Symbol && take("shr")) pending_angle = true;
    else expect(">");
    --generic_depth;
    return c.use_type(c.specialize(declaration, arguments, at));
}

namespace decl {

static bool routine_keyword(StringView word) {
    return word == "procedure" || word == "function" || word == "constructor" || word == "destructor" || word == "operator";
}

static String operator_name(At at) {
    StringView name = at->text();
    for (auto op : {"+", "-", "*", "/", "=", "<>", "<", "<=", ">", ">=", "div", "mod", "and", "or", "xor", "not", "shl", "shr", ":="})
        if (name == op) return op;
    static const Pair<StringView, StringView> names[] = {
        {"add", "+"}, {"subtract", "-"}, {"multiply", "*"}, {"divide", "/"},
        {"intdivide", "div"}, {"modulus", "mod"}, {"equal", "="}, {"notequal", "<>"},
        {"lessthan", "<"}, {"lessthanorequal", "<="}, {"greaterthan", ">"}, {"greaterthanorequal", ">="},
        {"positive", "+"}, {"negative", "-"}, {"logicalnot", "not"}, {"bitwisenot", "not"},
        {"logicaland", "and"}, {"logicalor", "or"}, {"logicalxor", "xor"},
        {"bitwiseand", "and"}, {"bitwiseor", "or"}, {"bitwisexor", "xor"},
        {"leftshift", "shl"}, {"rightshift", "shr"}, {"implicit", ":="}, {"explicit", "explicit"}
    };
    for (auto entry : names) if (name == entry.first) return String(entry.second);
    error(*at, "unsupported operator '" + at->spelling() + "'");
}

static void check_operator(Routine* r) {
    const String& op = r->operation;
    if (op.empty()) return;
    usize count = r->params.size();
    bool conversion = op == ":=" || op == "explicit";
    bool unary = op == "not" || conversion || r->at->text() == "positive" || r->at->text() == "negative";
    bool sign = (op == "+" || op == "-") && r->at->kind != TK::Id;
    if (count != (unary ? 1u : 2u) && !(sign && count == 1))
        error(*r->at, "invalid number of operator parameters");
    bool owns_operand = false;
    for (const Param& param : r->params) {
        if (param.pass == Pass::Var || param.pass == Pass::Out || param.def)
            error(*param.at, "operator parameters cannot be var, out or have defaults");
        owns_operand |= r->owner ? param.type == r->owner : param.type->kind == Kind::Record;
    }
    if (!owns_operand && !(conversion && (r->owner ? r->result == r->owner : r->result->kind == Kind::Record)))
        error(*r->at, "operator must have an operand of its record type");
    if ((op == "=" || op == "<>" || op == "<" || op == "<=" || op == ">" || op == ">=") && r->result->kind != Kind::Bool)
        error(*r->at, "comparison operator must return Boolean");
    if (r->is_virtual || r->abstract || r->constructor || r->destructor || r->varargs)
        error(*r->at, "invalid operator directive");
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

static bool assertion(Parser& p) {
    if (p.done() || p.pos->kind != TK::Assert) return false;
    p.c.assertions.push_back({p.scope, *p.next(), p.c.binding_limit(), {}});
    return true;
}

static bool more_declarations(Parser& p) {
    while (assertion(p)) {}
    return !p.done() && !section_end(*p.pos);
}

// Parameters and fields can shadow types of the same name. A type position
// searches for a type declaration, never an object field or parameter.
static Type* visible_type(Scope* scope, At id, u32 limit) {
    for (Scope* s = scope; s; s = s->parent) {
        Symbol* sym = s->lookup(id->text(), limit);
        if (!sym) break;
        if (sym->role == Role::Var && sym->type->kind == Kind::Forward)
            error(*id, "variable '" + id->spelling() + "' is not a type", sym->at, "variable declared here");
        if (sym->role == Role::Type) {
            scope->require_access(sym, id);
            return sym->type;
        }
    }
    return nullptr;
}

static Type* lookup_type(Parser& p) {
    bool explicit_specialize = !p.pos->mode.delphi && p.take("specialize");
    At id = p.ident();
    Type* t = visible_type(p.scope, id, p.binding_limit);
    if (!t && p.is(".")) {
        Scope* members = p.unit_qualifier(id);
        if (!members) error(*id, "unknown unit '" + id->spelling() + "'");
        id = p.ident();
        Symbol* sym = members->qualified(id->text(), p.binding_limit);
        if (sym && sym->role == Role::Type) t = sym->type;
    }
    if (t) t = p.specialization(t, id, explicit_specialize);
    while (t && !p.pending_angle && p.take(".")) {
        id = p.ident();
        Symbol* sym = p.scope->visible_member(t, id->text());
        if (!sym)
            if (auto* hidden = t->member(id->text())) p.scope->require_access(hidden, id, nullptr, t);
        if (!sym || sym->role != Role::Type) error(*id, "unknown nested type '" + id->spelling() + "'");
        t = sym->type;
        t = p.specialization(t, id);
    }
    if (t == p.b.pending_type) error(*id, "incomplete type '" + id->spelling() + "'");
    if (t) return t;
    error(*id, "unknown type '" + id->spelling() + "'");
}

// A routine signature references existing types. An open array is the
// parameter syntax "array of T", distinct from defining a dynamic array.
static Type* signature_type(Parser& p, bool result, Pass pass = Pass::Value) {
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
    if (open) return p.c.array(Kind::Open, t);
    if (t == p.b.text_file || t == p.b.binary_file) {
        if (result) error(*at, "a function cannot return a file");
        if (pass != Pass::Var && pass != Pass::Out) error(*at, "a file parameter must use var or out");
    }
    return t;
}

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

static void type_section(Parser& p, bool member = false) {
    auto begins = [&]() { return p.peek(1) == "=" || p.peek(1) == "<" || (!p.pos->mode.delphi && p.is("generic")); };
    if (!more_declarations(p) || (member && !begins())) p.fail("expected type declaration");
    usize first = p.c.types.size();
    Vec<Pair<Type*, Scope*>> pending;
    auto* outer = p.pending_pointers;
    p.pending_pointers = &pending;
    while (more_declarations(p)) {
        if (member && !begins()) break;
        bool generic_keyword = !p.pos->mode.delphi && p.take("generic");
        At id = p.ident();
        if (generic_keyword || p.is("<")) {
            if (p.c.generic_owner) error(*id, "nested generic declarations are unsupported");
            if (!generic_keyword && !id->mode.delphi) error(*id, "generic declaration requires generic");
            auto declaration = std::make_unique<Generic>();
            Generic* g = declaration.get();
            p.c.generics.push_back(std::move(declaration));
            g->at = id;
            g->scope = p.c.scope(p.scope);
            Type* generic_type = p.c.type(Kind::Generic, id);
            generic_type->generic = generic_type->generic_owner = g;
            p.c.define(p.scope, id, Role::Type, generic_type);
            p.c.generic_owner = g;
            Scope* enclosing = p.scope;
            p.scope = g->scope;
            p.expect("<");
            do {
                At name = p.ident();
                if (name->text() == id->text()) error(*name, "generic parameter duplicates the type name");
                Type* param = p.c.type(Kind::Parameter, name);
                p.c.define(p.scope, name, Role::Type, param);
                g->parameters.push_back(param);
                if (p.is(":")) p.fail("generic type constraints are unsupported");
            } while (p.take(","));
            if (!p.take(">=")) {
                p.expect(">");
                p.expect("=");
            }
            p.c.define(p.scope, id, Role::Type, p.b.pending_type);
            g->body = p.parse_type(id);
            p.scope->local(id->text())->type = g->body;
            p.scope = enclosing;
            p.c.generic_owner = nullptr;
            p.expect(";");
            continue;
        }
        p.expect("=");
        // A definition already hides imported and enclosing aliases of
        // the same name. Pointer targets can still wait for this section.
        Symbol* binding = p.scope->local(id->text());
        if (!binding) binding = p.c.define(p.scope, id, Role::Type, p.b.pending_type);
        Type* t = p.parse_type(id);
        if (binding->at != id)
            error(*id, "duplicate identifier '" + id->spelling() + "'", binding->at, "previous declaration here");
        binding->type = t;
        // Do not overwrite an aliased type's identity.
        if (t->at == id && t->name.empty()) t->name = id->text();
        p.expect(";");
    }
    p.pending_pointers = outer;
    // An unqualified ^T in this section may refer to a later T even when
    // an imported type with the same spelling is already visible.
    bool changed = false;
    for (auto& [ptr, scope] : pending) {
        Type* target = visible_type(scope, ptr->at, p.binding_limit);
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
        if (take(":")) t = decl::signature_type(*this, false, pass);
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
    if (c.generic_owner) fail("methods in generic types are unsupported");
    At keyword = next();
    bool operation = keyword->text() == "operator";
    if (!owner && pos->kind == TK::Id && peek(1) == ".") {
        At id = ident();
        Symbol* sym = scope->lookup(id->text(), binding_limit);
        if (!sym || sym->role != Role::Type || !sym->type->members)
            error(*id, "unknown method owner '" + id->spelling() + "'");
        owner = sym->type;
        expect(".");
    }
    if (operation && ((class_method && !owner) || (owner && (!class_method || owner->kind != Kind::Record))))
        error(*keyword, "class operator requires a record owner");
    Routine* r = c.routine(operation ? next() : ident());
    if (operation) r->operation = decl::operator_name(r->at);
    r->name = operation ? "$operator" + r->operation : r->at->text();
    r->owner = owner;
    r->class_method = class_method;
    r->is_static = r->is_overload = operation;
    r->constructor = keyword->text() == "constructor";
    r->destructor = keyword->text() == "destructor";
    r->nested = proc != nullptr;
    r->parent = proc;
    Scope* enclosing = scope;
    if (owner && !header) {
        // The implementation may repeat a signature using nested type names.
        scope = c.scope(enclosing);
        scope->owner = owner;
    }
    if (take("(")) r->params = parameters();
    if (header && owner && !r->at->mode.delphi) {
        for (const Param& param : r->params)
            if (auto* member = scope->visible_member(owner, param.name))
                error(*param.at, "duplicate identifier '" + param.at->spelling() + "'", member->at, "member declared here");
    }
    r->result = b.nothing;
    if (operation && pos->kind == TK::Id && peek(1) == ":") r->operator_result = ident()->text();
    if ((keyword->text() == "function" || operation) && take(":")) r->result = decl::signature_type(*this, true);
    if (operation && r->result == b.nothing) error(*r->at, "missing operator result type");
    scope = enclosing;
    expect(";");
    At inline_at = nullptr, varargs_at = nullptr, abstract_at = nullptr;
    for (;;) {
        if (take("virtual") || take("dynamic")) r->is_virtual = true;
        else if (take("override")) r->is_override = r->is_virtual = true;
        else if (is("abstract")) { abstract_at = next(); r->abstract = true; }
        else if (take("static")) r->is_static = true;
        else if (take("overload")) r->is_overload = true;
        else if (is("forward")) {
            if (header) fail("forward is not allowed in an interface or method declaration");
            if (r->external) fail("forward cannot follow external");
            next();
            r->forward = true;
        } else if (is("inline")) { inline_at = next(); r->inline_hint = inline_at->mode.inlining; }
        else if (take("noinline")) r->no_inline = true;
        else if (take("noreturn")) r->no_return = true;
        else if (is("varargs")) { varargs_at = next(); r->varargs = true; }
        else if (take("external")) {
            if (r->nested) error(*r->at, "a nested routine cannot be external");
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
    if (abstract_at && !(owner && r->is_virtual && header))
        error(*abstract_at, "only a virtual method declaration can be abstract");
    if (inline_at && (r->no_inline || r->external))
        error(*inline_at, r->external ? "inline conflicts with external" : "inline conflicts with noinline");
    if (varargs_at && !(r->external && (r->convention == Convention::Cdecl || r->convention == Convention::Cppdecl)))
        error(*varargs_at, "varargs requires an external cdecl or cppdecl routine");
    if (r->no_return && (r->constructor || r->destructor || r->is_virtual || r->abstract ||
                         (owner && owner->kind == Kind::Interface)))
        error(*r->at, "noreturn is not allowed on constructors, destructors or virtual methods");
    bool prototype = header || r->forward || r->external || r->abstract;
    decl::check_operator(r);
    r = c.declare(scope, r, prototype, keyword->text() == "function" && r->result == b.nothing);
    if (prototype) return;
    Parser body(c, r->scope, pos, end);
    body.declarations();
    // A forward's implementation sees intervening declarations. Each
    // nested body also sees just the enclosing names available here.
    r->binding_limit = c.binding_limit();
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
        if (!id->mode.delphi && t->kind == Kind::Class) {
            if (auto* prev = p.scope->visible_member(t->base, id->text()))
                error(*id, "duplicate identifier '" + id->spelling() + "'", prev->at, "inherited member declared here");
        }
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

static bool property_method(Routine* method, Symbol* prop, bool write) {
    if (method->constructor || method->destructor || method->is_static) return false;
    if (write ? method->result->kind != Kind::Void : !same_storage(method->result, prop->type)) return false;
    usize n = prop->indices.size() + (prop->fixed_index ? 1 : 0) + usize(write);
    auto& params = method->params;
    if (params.size() < n || (params.size() > n && !params[n].def)) return false;
    for (usize i = 0; i < n; ++i) {
        const Param* index = i < prop->indices.size() ? &prop->indices[i] : nullptr;
        auto pass = [](Pass v) { return v == Pass::Const ? Pass::Value : v; };
        if (pass(params[i].pass) != (index ? pass(index->pass) : Pass::Value)) return false;
        Type* type = index ? index->type : prop->type;
        if (i == prop->indices.size() && prop->fixed_index) type = prop->fixed_index->type;
        if (!same_storage(params[i].type, type)) return false;
    }
    return true;
}

static Vec<Symbol*> property_path(Parser& p, Type* owner, Symbol* prop, bool write) {
    Vec<Symbol*> path;
    Type* receiver = owner;
    for (;;) {
        At id = p.ident();
        Symbol* sym = p.scope->visible_member(receiver, id->text());
        if (!sym) {
            if (auto* hidden = receiver->member(id->text())) p.scope->require_access(hidden, id, nullptr, receiver);
            error(*id, "unknown property accessor '" + id->spelling() + "'");
        }
        if (sym->composed) error(*id, "property accessor must name the containing field explicitly");
        if (path.empty() && sym->role == Role::Routine) {
            for (auto* s = sym; s; s = s->overload) {
                if (!p.scope->accessible(s, receiver) || !property_method(s->routine, prop, write)) continue;
                path.push_back(s);
                return path;
            }
            error(*id, "incompatible property accessor '" + id->spelling() + "'", sym->at, "method declared here");
        }
        if (sym->role != Role::Field) error(*id, "expected a field or method for property access");
        path.push_back(sym);
        if (!p.take(".")) {
            if (!prop->indices.empty() || !same_storage(sym->type, prop->type))
                error(*id, "incompatible property field '" + id->spelling() + "'", sym->at, "field declared here");
            return path;
        }
        if (sym->type->kind != Kind::Record) error(*id, "expected a record field in property accessor");
        receiver = sym->type;
    }
}

static void property(Parser& p, Type* t) {
    At id = p.ident();
    Vec<Param> indices;
    if (p.take("[")) indices = p.parameters("]");
    for (const Param& index : indices)
        if (index.def) error(*index.at, "property index cannot have a default value");
    p.expect(":");
    Type* type = p.parse_type();
    Unique<Expr> fixed;
    if (p.take("index")) {
        At at = p.pos;
        Expr value = p.constant_value();
        // Integer selectors bind to Integer even for Byte or Word constants.
        // Folded literals can have a wider intermediate than their value.
        if (!value.constant || !value.type->ordinal() ||
            (value.type->bytes > 4 && (!value.literal || value.value < INT32_MIN || value.value > UINT32_MAX)))
            error(*at, "property index must be an ordinal constant of at most 32 bits");
        if (value.type->kind == Kind::Int) value = ordinal_value(p.b.i32, i32(value.value), false);
        value.origin = at;
        fixed = std::make_unique<Expr>(std::move(value));
    }
    Symbol* prop = p.c.define(t->members, id, Role::Property, type);
    prop->indices = std::move(indices);
    prop->fixed_index = std::move(fixed);
    if (p.take("read")) prop->reader = property_path(p, t, prop, false);
    if (p.take("write")) prop->writer = property_path(p, t, prop, true);
    if (prop->reader.empty() && prop->writer.empty()) p.fail("expected property accessor");
    p.expect(";");
    if (p.take("default")) {
        if (prop->indices.empty()) error(*id, "default property must be indexed");
        if (t->default_prop) error(*id, "duplicate default property", t->default_prop->at, "first default property");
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
            Symbol* binding = p.scope->local(type->name);
            if (binding->at != named)
                error(*named, "duplicate identifier '" + named->spelling() + "'", binding->at, "previous declaration here");
            binding->type = type;
            if (p.c.generic_owner && p.c.generic_owner->at == named) p.c.generic_owner->body = type;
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
        p.scope->helpers.push_back({type, p.c.binding_limit()});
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
            auto ancestor = [&]() {
                At name = p.pos;
                Type* t = lookup_type(p);
                if ((t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members)
                    error(*name, "incomplete ancestor type '" + name->spelling() + "'", t->at, "forward declaration");
                return t;
            };
            Type* parent = ancestor();
            if (parent->kind != k && !(k == Kind::Class && parent->kind == Kind::Interface))
                error(*id, "invalid ancestor type");
            for (Type* t = parent; t; t = t->base)
                if (t == type) error(*id, "circular inheritance");
            if (k == Kind::Class && parent->kind == Kind::Interface) type->interfaces.push_back(parent);
            else type->base = parent;
            while (p.take(",")) type->interfaces.push_back(ancestor());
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
            if (p.is("private")) p.scope->visibility = strict ? Visibility::StrictPrivate : Visibility::Private;
            else if (p.is("protected")) p.scope->visibility = strict ? Visibility::StrictProtected : Visibility::Protected;
            else p.scope->visibility = Visibility::Public;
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
    if (p.generic_depth > 1 && at->kind == TK::Symbol && op == "shr") return false;
    return op == ".." || op == "(" || op == "+" || op == "-" || op == "*" || op == "div"
        || op == "mod" || op == "shl" || op == "shr" || op == "or" || op == "and" || op == "xor";
}

} // namespace decl

Type* Parser::parse_type(At named) {
    if (is("type") && peek(1) == "helper" && peek(2) == "for") {
        if (!pos->mode.type_helpers) fail("type helper requires modeswitch typehelpers");
        return decl::aggregate(*this, named, Kind::Helper, false);
    }
    bool distinct = is("type") && peek(1) != "of" && take("type");
    bool inquiry = is("type") && peek(1) == "of";
    bool packed = take("packed");
    At start = pos;
    if (take("^")) {
        Type* ptr = decl::reference_type(*this, false);
        ptr->pointer_math = start->mode.pointer_math;
        return ptr;
    }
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
            return c.array(Kind::Dynamic, base);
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
            t->result = decl::signature_type(*this, true);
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
            Expr operand = postfix(primary(), nullptr, Designator::TypeOf);
            if (operand.type == b.pending_type) error(*start, "type of refers to an incomplete declaration");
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
                // Reserve the entire group before binding its type and
                // array bounds. Its initializer sees the completed type.
                usize first = scope->vars.size();
                Symbol* sym = nullptr;
                for (At id : ids) {
                    sym = c.define(scope, id, Role::Var, b.pending_type);
                    sym->threadvar = threadvar;
                }
                Type* t = parse_type();
                for (usize i = 0; i < ids.size(); ++i) scope->vars[first + i]->type = t;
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
                    sym->absolute_target = e.storage;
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
