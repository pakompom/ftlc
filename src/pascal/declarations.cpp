// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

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

static void check_operator(Parser& p, Routine* r) {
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
        owns_operand |= r->owner ? param.type == r->owner : param.type->operator_operand();
    }
    if (!owns_operand && !(conversion && (r->owner ? r->result == r->owner : r->result->operator_operand()))) {
        if (r->owner) error(*r->at, "operator must have an operand of its record type");
        Type* a = r->params[0].type;
        Type* b = conversion ? r->result : r->params.back().type;
        // An operator cannot replace a meaning the language already defines.
        auto text = [](Type* t) {
            return t->str() || t->kind == Kind::Char || ((t->array() || t->kind == Kind::Pointer) && t->base->kind == Kind::Char);
        };
        bool numbers = (a->ordinal() || a->real()) && (b->ordinal() || b->real());
        if (numbers || (text(a) && text(b)) || (a->pointer() && (b->pointer() || b->kind == Kind::Int)) || a->kind == Kind::Set || b->kind == Kind::Set)
            error(*r->at, "operator requires a record or fixed array operand");
        p.c.scalar_operators = true;
    }
    if ((op == "=" || op == "<>" || op == "<" || op == "<=" || op == ">" || op == ">=") && r->result->kind != Kind::Bool)
        error(*r->at, "comparison operator must return Boolean");
    if (r->is_virtual || r->abstract || r->constructor || r->destructor || r->varargs)
        error(*r->at, "invalid operator directive");
}

static bool hint(Parser& p);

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
        || w == "finalization" || w == "class" || w == "asm" || routine_keyword(w) ||
        (w == "generic" && !t.mode.delphi && (routine_keyword((&t)[1].text()) || (&t)[1].text() == "class"));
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
static Type* visible_type(Scope* scope, At id, u32 limit, usize arguments = 0, bool warn = false) {
    for (Scope* s = scope; s; s = s->parent) {
        Symbol* sym = s->lookup(id->text(), limit);
        if (!sym) break;
        if (sym->role == Role::Var && sym->type->kind == Kind::Forward)
            error(*id, "variable '" + id->spelling() + "' is not a type", sym->at, "variable declared here");
        if (sym->role == Role::Type) {
            sym = s->type(id->text(), arguments, limit);
            scope->require_access(sym, id);
            if (warn && sym->type->kind != Kind::Generic) sym->warn_deprecated(id);
            return sym->type;
        }
    }
    return nullptr;
}

static Type* lookup_type(Parser& p) {
    bool explicit_specialize = !p.pos->mode.delphi && p.take("specialize");
    At id = p.ident();
    Type* t = visible_type(p.scope, id, p.binding_limit, p.generic_arity(), true);
    if (!t && p.is(".")) {
        Scope* members = p.unit_qualifier(id);
        if (!members) error(*id, "unknown unit '" + id->spelling() + "'");
        if (p.pos[1].kind == TK::Id) explicit_specialize |= p.take("specialize");
        id = p.ident();
        Symbol* sym = members->type(id->text(), p.generic_arity(), p.binding_limit, true);
        if (sym) {
            if (sym->type->kind != Kind::Generic) sym->warn_deprecated(id);
            t = sym->type;
        }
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
    error(*id, "unknown type '" + id->spelling() + "'");
}

// A routine signature references existing types. An open array is the
// parameter syntax "array of T", distinct from defining a dynamic array.
// A helper extends a type. It does not describe any storage itself.
static Type* stored(Type* t, At at) {
    Type* element = t;
    while (element->array()) element = element->base;
    if (element->kind == Kind::Helper) error(*at, "helper type '" + display_type(element) + "' cannot be used here");
    return t;
}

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
    stored(t, at);
    if (open) return p.c.array(Kind::Open, t);
    if (t == p.b.text_file || t == p.b.binary_file) {
        if (result) error(*at, "a function cannot return a file");
        if (pass != Pass::Var && pass != Pass::Out) error(*at, "a file parameter must use var or out");
    }
    return t;
}

} // namespace decl

Type* signature_type(Parser& p) { return decl::signature_type(p, true); }
Convention routine_convention(Parser& p) { return decl::convention(p.next()->text()); }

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

static bool hint(Parser& p);

static void end_type(Parser& p, Symbol* binding) {
    while (!p.is(";")) {
        At at = p.pos;
        if (!hint(p)) break;
        if (at->text() == "deprecated") binding->deprecated = p.pos[-1].kind == TK::Text ? p.pos - 1 : at;
    }
    p.expect(";");
}

static Generic* new_generic(Parser& p, At id, Vec<Generic::Parameter> parameters, bool routine = false) {
    p.c.generic_routines |= routine;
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

// Find the end of a generic's type without binding any of its names. Only
// structured types contain semicolons, and each of them closes with "end".
static void skip_type(Parser& p) {
    At start = p.pos;
    for (int depth = 0, parens = 0;; ++p.pos) {
        if (p.done()) error(*start, "unterminated generic type");
        bool nested = depth || parens;
        if (!nested && p.is(";")) {
            // A calling convention can follow a procedural type's semicolon.
            if (convention(p.peek(1)) == Convention::Default || p.peek(2) != ";") return;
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
            if (!generic_keyword && !id->mode.delphi) error(*id, "generic declaration requires generic");
            auto parameters = p.generic_parameters();
            for (const auto& parameter : parameters)
                if (parameter.at->text() == id->text()) error(*parameter.at, "generic parameter duplicates the type name");
            if (!p.take(">=")) p.expect("=");
            At start = p.pos;
            skip_type(p);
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
                g->body = {start, p.pos};
                g->forward = false;
                p.c.complete_forward(g);
            } else {
                g = new_generic(p, id, std::move(parameters));
                g->body = {start, p.pos};
                g->forward = p.pos == start + 1 && (start->text() == "class" || start->text() == "interface");
            }
            end_type(p, g->binding);
            continue;
        }
        p.expect("=");
        // A definition already hides imported and enclosing aliases of
        // the same name. Pointer targets can still wait for this section.
        Symbol* binding = p.scope->local(id->text());
        if (binding && binding->role == Role::Type) binding = binding->type_variant(false);
        if (!binding || binding->type->kind == Kind::Generic)
            binding = p.c.define(p.scope, id, Role::Type, p.b.pending_type);
        Type* t = p.parse_type(id);
        if (binding->at != id)
            error(*id, "duplicate identifier '" + id->spelling() + "'", binding->at, "previous declaration here");
        binding->type = t;
        // Do not overwrite an aliased type's identity.
        if (t->at == id && t->name.empty()) t->name = id->text();
        end_type(p, binding);
    }
    p.pending_pointers = outer;
    // An unqualified ^T in this section may refer to a later T even when
    // an imported type with the same spelling is already visible.
    bool changed = false;
    for (auto& [ptr, scope] : pending) {
        Type* target = visible_type(scope, ptr->at, p.binding_limit);
        if (!target) error(*ptr->at, "unknown pointer target '" + ptr->at->spelling() + "'");
        if (target->kind == Kind::Generic)
            error(*ptr->at, "generic type requires type arguments", target->at, "generic declared here");
        if (ptr->kind == Kind::ClassRef) {
            if (target->kind != Kind::Class) error(*ptr->at, "expected a class type");
            if (!target->meta) target->meta = ptr;
        }
        changed |= ptr->base != target;
        ptr->base = target;
    }
    for (usize i = first; i < p.c.types.size(); ++i) {
        Type* t = p.c.types[i].get();
        if ((t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members && t->at->mode.delphi)
            error(*t->at, "incomplete type '" + t->at->spelling() + "'");
        if (changed) refresh_reference(t, pending.front().first->at);
    }
}

// Class references have a fixed representation before their members are known.
// In ObjFPC they can cross const, var and routine declarations, but must complete in
// their own lexical declaration scope (and before a unit's implementation).
static void complete_types(Scope* scope) {
    for (const auto& [name, sym] : scope->names) {
        Type* t = sym->type;
        if (sym->role == Role::Type && (t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members)
            error(*t->at, "incomplete type '" + t->at->spelling() + "'");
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
    int depth = 1, records = 0;
    while (depth) {
        if (done()) error(*start, "unterminated begin block");
        // An anonymous routine can declare a record. Its variant part has
        // no end of its own.
        int nesting = pos->kind == TK::Id && !pos->escaped ? pos->word->nesting : 0;
        if (nesting == Lexeme::record) ++records;
        else if (records) records -= nesting < 0;
        else depth += nesting;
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

static bool routine_directive(StringView word) {
    static const UnorderedSet<StringView> names = {
        "virtual", "dynamic", "override", "abstract", "static", "overload", "forward", "inline", "noinline", "noreturn",
        "varargs", "external", "message", "cdecl", "stdcall", "register", "pascal", "safecall", "cppdecl", "syscall",
        "reintroduce", "final", "platform", "deprecated", "experimental", "unimplemented", "library"
    };
    return names.contains(word);
}

// Pass over a generic routine without binding it, up to its last semicolon.
bool Parser::skip_routine(bool header) {
    At start = pos;
    ++pos;
    for (int parens = 0; parens || !is(";"); ++pos) {
        if (done()) error(*start, "unterminated routine declaration");
        if (is("(") || is("[")) ++parens;
        if (is(")") || is("]")) --parens;
    }
    ++pos;
    while (pos->kind == TK::Id && !pos->escaped && routine_directive(pos->text())) {
        if (is("virtual") || is("dynamic") || is("override") || is("abstract") || is("message"))
            fail("a generic method cannot be virtual or a message handler");
        header |= is("forward") || is("external");
        while (!is(";")) next();
        ++pos;
    }
    if (header) return true;
    for (int depth = 0; depth || !is("begin"); ++pos) {
        if (done()) error(*start, "missing body of routine");
        StringView before = pos[-1].text();
        bool type = before == "=" || before == "packed" || before == ":" || before == "of";
        if (is("record") || (type && (is("object") || is("class") || is("interface")) && peek(1) != "of")) ++depth;
        else if (is("end")) --depth;
        else if (!depth && !type && decl::routine_keyword(peek())) {
            skip_routine(false);
            --pos;
        }
    }
    capture_body();
    expect(";");
    return false;
}

// A separate body can leave out the constraints of its declaration, but not
// change them. Only Delphi permits repeating them.
static void check_repeated(const Vec<Generic::Parameter>& body, const Generic& declared) {
    for (usize i = 0; i < body.size(); ++i) {
        const Range &a = body[i].constraint, &b = declared.parameters[i].constraint;
        if (!a) continue;
        bool same = body[i].at->mode.delphi && a.end - a.begin == b.end - b.begin;
        for (At x = a.begin, y = b.begin; same && x < a.end; ++x, ++y) same = x->text() == y->text();
        if (!same) error(*a.begin, "generic constraint differs from the declaration", declared.parameters[i].at, "declared here");
    }
}

// Declare a generic routine, or attach the body of an earlier declaration.
void Parser::generic_routine(At start, At name, Type* owner, bool header, bool class_method) {
    auto parameters = generic_parameters();
    At signature = pos;
    if (start->text() == "constructor" || start->text() == "destructor")
        error(*name, "a constructor or destructor cannot have generic parameters");
    pos = start;
    header = skip_routine(header);
    Range tokens{start, pos};
    // The body repeats its declaration's parameter list, or leaves it out.
    auto same_signature = [&](const Generic& g) {
        if (g.parameters.size() != parameters.size()) return false;
        if (signature->text() != "(") return true;
        At a = g.body.begin, b = signature;
        while (a->text() != "(" && a < g.body.end) ++a;
        for (int depth = 0; a < g.body.end; ++a, ++b) {
            if (a->text() != b->text()) return false;
            if (a->text() == "(") ++depth;
            if (a->text() == ")" && !--depth) return true;
        }
        return false;
    };
    String key = generic_name(name->text());
    if (!header) {
        Scope* scopes[] = {owner ? owner->members : scope, owner || !scope->module ? nullptr : scope->module->exports};
        for (auto* where : scopes) if (where)
            for (auto* s = where->local(key); s; s = s->overload) {
                auto* g = s->type->generic;
                if (!g->header || !g->definitions.empty() || !same_signature(*g)) continue;
                check_repeated(parameters, *g);
                g->definitions.push_back({tokens, scope, c.binding_limit(), class_method});
                return;
            }
        if (owner) error(*name, "no matching declaration for method '" + name->text() + "'");
    }
    Generic* g = decl::new_generic(*this, name, std::move(parameters), true);
    g->body = tokens;
    g->header = header;
    g->class_method = class_method;
}

void Parser::parse_routine(bool header, Type* owner, bool class_method) {
    bool generic_keyword = !pos->mode.delphi && take("generic");
    if (generic_keyword && take("class")) class_method = true;
    At keyword = next();
    if (!decl::routine_keyword(keyword->text())) error(*keyword, "expected routine declaration");
    bool operation = keyword->text() == "operator";
    // Resolve each type in front of the method name, e.g. TOuter<T>.TInner.
    while (!owner || !header) {
        if (pos->kind != TK::Id) break;
        At after = pos + 1;
        if (after->text() == "<" && after->kind == TK::Symbol)
            while (after->kind != TK::End && after->text() != ">" && after->text() != "(") ++after;
        if (after->text() == ">") ++after;
        if (after->text() != "." || after->kind != TK::Symbol) break;
        At id = ident();
        Symbol* sym = owner ? owner->members->local(id->text()) : scope->lookup(id->text(), binding_limit);
        if (!sym || sym->role != Role::Type) error(*id, "unknown method owner '" + id->spelling() + "'");
        owner = sym->type_variant(is("<"))->type;
        Vec<Generic::Parameter> names;
        if (is("<")) names = generic_parameters();
        if (Generic* g = owner->generic) {
            if (names.empty() && id->mode.delphi) error(*id, "generic method owner requires type parameters");
            if (!names.empty()) g = g->by_arity(names.size());
            if (!names.empty() && names.size() != g->parameters.size()) error(*id, "wrong number of generic owner parameters");
            for (usize i = 0; i < names.size(); ++i)
                if (names[i].at->text() != g->parameters[i].at->text())
                    error(*names[i].at, "generic method owner parameters differ from declaration");
            if (owner->kind == Kind::Generic) {
                check_repeated(names, *g);
                // Each specialization will replay this body with its own types.
                pos = keyword;
                skip_routine(false);
                g->definitions.push_back({{keyword, pos}, scope, c.binding_limit(), class_method});
                return;
            }
        } else if (!names.empty()) error(*id, "type is not generic");
        if (!owner->members) error(*id, "unknown method owner '" + id->spelling() + "'");
        expect(".");
    }
    auto* specialized = instance && instance->declaration->routine ? std::exchange(instance, nullptr) : nullptr;
    if (!operation && pos->kind == TK::Id && peek(1) == "<") {
        At name = ident();
        if (!specialized) {
            if (!generic_keyword && !name->mode.delphi && !c.frozen_order) error(*name, "generic routine requires generic");
            return generic_routine(keyword, name, owner, header, class_method);
        }
        generic_parameters();
        --pos;
        // Continue at the name with the parameters already bound.
        At rest = pos + 1;
        return routine_header(keyword, name, rest, owner, header, class_method, specialized);
    }
    if (generic_keyword) fail("expected generic parameters");
    At name = operation ? next() : ident();
    routine_header(keyword, name, pos, owner, header, class_method, nullptr);
}

void Parser::routine_header(At keyword, At name, At rest, Type* owner, bool header, bool class_method, generic::Instance* specialized) {
    pos = rest;
    bool operation = keyword->text() == "operator";
    if (operation && ((class_method && !owner) || (owner && (!class_method || owner->kind != Kind::Record))))
        error(*keyword, "class operator requires a record owner");
    Routine* r = c.routine(name);
    r->instance = specialized;
    if (operation) r->operation = decl::operator_name(r->at);
    r->name = operation ? "$operator" + r->operation : r->at->text();
    r->owner = owner;
    r->class_method = class_method;
    r->is_static = r->is_overload = operation;
    r->constructor = keyword->text() == "constructor";
    r->destructor = keyword->text() == "destructor";
    if (class_method && (r->constructor || r->destructor)) {
        // Runs once around the lifetime of its unit. It has no instance and
        // cannot be called, so it never competes with a real constructor.
        r->name = r->constructor ? "$class_constructor" : "$class_destructor";
        r->class_init = r->is_static = true;
    }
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
            if (header && !specialized) fail("forward is not allowed in an interface or method declaration");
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
        } else if (take("reintroduce") || take("final") || decl::hint(*this)) {
            // These directives do not change the calling sequence.
        } else break;
        expect(";");
    }
    if (owner && owner->kind == Kind::Helper && !r->class_init) {
        // Delphi accepts virtual here, but the call always binds statically.
        if ((r->is_virtual && !r->at->mode.delphi) || r->abstract || r->destructor)
            error(*r->at, "a helper method cannot be virtual, abstract or a destructor");
        r->is_virtual = r->is_override = false;
    }
    if (owner && header && (owner->kind == Kind::Helper ? owner->base : owner)->kind == Kind::Record && !owner->object_type && r->constructor && !r->class_init && r->params.empty())
        error(*r->at, "a record constructor requires a parameter");
    if (abstract_at && owner && owner->sealed) error(*abstract_at, "a sealed type cannot have abstract methods");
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
    decl::check_operator(*this, r);
    if (r->class_init && (!r->params.empty() || r->is_virtual))
        error(*r->at, "a class constructor cannot have parameters or be virtual");
    r = c.declare(scope, r, prototype, keyword->text() == "function" && r->result == b.nothing);
    r->header = {keyword, pos};
    // A replayed generic is part of the text around its declaration.
    bool written = !c.specialization_depth;
    if (prototype) {
        if (written && header && !owner)
            c.active_module->exported.push_back({r->header, operation ? nullptr : r->at->word->folded});
        else if (written && !header && !proc) c.active_module->routines.push_back(r->header);
        return;
    }
    Parser body(c, r->scope, pos, end);
    {
        LocalNames names(c, r->cpp + "_");
        body.declarations();
    }
    // A forward's implementation sees intervening declarations. Each
    // nested body also sees just the enclosing names available here.
    r->binding_limit = c.binding_limit();
    r->body = body.capture_body();
    pos = body.pos;
    expect(";");
    r->source = {keyword, pos};
    if (written && !proc) c.active_module->routines.push_back(r->source);
}

namespace decl {

// Hint directives document a declaration without changing its meaning.
static bool hint(Parser& p) {
    if (p.take("deprecated")) {
        if (p.pos->kind == TK::Text) ++p.pos;
        return true;
    }
    return p.take("platform") || p.take("experimental") || p.take("unimplemented") || p.take("library");
}

// Class variables and typed constants live once per type, in the storage
// of the declaring unit.
static void static_storage(Parser& p, Symbol* sym) {
    if (p.c.groups) return p.c.late_variables.push_back(sym);
    Scope* unit = sym->scope;
    while (unit != unit->module->impl && unit != unit->module->exports) unit = unit->parent;
    unit->vars.push_back(sym);
}

static void constants(Parser& p, bool member);
static void variables(Parser& p, bool threadvar, bool member);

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
    At at = p.pos;
    Type* field = stored(p.parse_type(), at);
    while (hint(p)) {}
    if (p.is(";") && p.peek(1) == "static" && p.peek(2) == ";") {
        p.pos += 3;
        for (At id : ids) static_storage(p, p.c.define(t->members, id, Role::Var, field));
        return;
    }
    for (At id : ids) {
        if ((!id->mode.delphi && t->kind == Kind::Class) || t->object_type) {
            if (auto* prev = p.scope->visible_member(t->base, id->text()))
                error(*id, "duplicate identifier '" + id->spelling() + "'", prev->at, "inherited member declared here");
        }
        Symbol* sym = p.c.define(t->members, id, Role::Field, field);
        sym->variant = arm;
        t->fields.push_back(sym);
    }
    if (!p.is(terminator)) p.expect(";");
}

static void variant_fields(Parser& p, Type* t, int arm, StringView terminator) {
    At tag = nullptr;
    if (p.peek(1) == ":") {
        tag = p.ident();
        p.expect(":");
    }
    Type* selector = p.parse_type();
    if (!selector->ordinal()) p.fail("expected ordinal variant selector");
    if (tag) {
        t->fields.push_back(p.c.define(t->members, tag, Role::Field, selector));
        t->fields.back()->variant = arm;
    }
    p.expect("of");
    do {
        do {
            p.ordinal();
            if (p.take("..")) p.ordinal();
        } while (p.take(","));
        p.expect(":");
        p.expect("(");
        int inner = int(t->arms.size());
        t->arms.push_back(arm);
        while (!p.take(")")) {
            if (p.take(";")) continue;
            if (p.take("case")) variant_fields(p, t, inner, ")");
            else field_group(p, t, inner, ")");
        }
    } while (p.take(";") && !p.is(terminator));
}

static bool property_method(Routine* method, Symbol* prop, bool write) {
    if (method->constructor || method->destructor) return false;
    if (prop->class_member ? !method->class_method || method->is_virtual : method->is_static) return false;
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
        bool shared = sym->role == Role::Var && path.empty();
        if (!shared && (sym->role != Role::Field || (prop->class_member && path.empty())))
            error(*id, prop->class_member ? "expected a class variable or class method for property access"
                                          : "expected a field or method for property access");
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

static void property(Parser& p, Type* t, bool class_member) {
    At id = p.ident();
    Vec<Param> indices;
    if (p.take("[")) indices = p.parameters("]");
    for (const Param& index : indices)
        if (index.def) error(*index.at, "property index cannot have a default value");
    Symbol* inherited = nullptr;
    Type* type;
    Unique<Expr> fixed;
    if (indices.empty() && !p.is(":") && t->kind == Kind::Class && t->base) {
        inherited = p.scope->visible_member(t->base, id->text());
        if (!inherited) {
            if (auto* hidden = t->base->member(id->text())) p.scope->require_access(hidden, id, t, t->base);
        }
        if (!inherited || inherited->role != Role::Property)
            error(*id, "no inherited property '" + id->spelling() + "'");
        type = inherited->type;
        indices = inherited->indices;
        if (inherited->fixed_index) fixed = std::make_unique<Expr>(*inherited->fixed_index);
    } else {
        p.expect(":");
        type = p.parse_type();
    }
    if (!inherited && p.take("index")) {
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
    prop->class_member = class_member;
    prop->indices = std::move(indices);
    prop->fixed_index = std::move(fixed);
    if (inherited) {
        prop->reader = inherited->reader;
        prop->writer = inherited->writer;
    }
    if (p.take("read")) prop->reader = {t, property_path(p, t, prop, false)};
    if (p.take("write")) prop->writer = {t, property_path(p, t, prop, true)};
    if (prop->reader.empty() && prop->writer.empty()) p.fail("expected property accessor");
    // These are streaming metadata, not instance initializers. Keep checking
    // their types even though property RTTI/streaming is not implemented.
    if (class_member && (p.is("stored") || p.is("default") || p.is("nodefault")) )
        p.fail("a class property has no streaming metadata");
    if (p.take("stored")) {
        At at = p.pos;
        if (!p.take("true") && !p.take("false")) {
            Type* receiver = t;
            do {
                At name = p.ident();
                Symbol* sym = p.scope->visible_member(receiver, name->text());
                if (!sym) p.scope->unknown(name, receiver);
                Type* result = sym->routine ? sym->routine->result : sym->type;
                if (!p.is(".") && result->kind != Kind::Bool) error(*at, "stored requires a Boolean member");
                receiver = result;
            } while (p.take("."));
        }
    }
    if (p.take("default")) {
        At at = p.pos;
        if (!prop->indices.empty() || !(type->ordinal() || (type->kind == Kind::Set && type->bytes <= 4)))
            error(*at, "property cannot have a default value");
        Expr value = p.constant_value(type);
        if (value.constant && (value.value < INT32_MIN || value.value > i64(UINT32_MAX)))
            error(*at, "property default must fit in 32 bits");
        p.convert(std::move(value), type);
    } else p.take("nodefault");
    p.expect(";");
    if (p.take("default")) {
        if (prop->indices.empty()) error(*id, "default property must be indexed");
        if (t->default_prop) error(*id, "duplicate default property", t->default_prop->at, "first default property");
        prop->default_property = true;
        t->default_prop = prop;
        p.expect(";");
    } else if (inherited && inherited->default_property && !t->default_prop) {
        prop->default_property = true;
        t->default_prop = prop;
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

static bool visibility(Parser& p) {
    if (p.peek(1) == ":" || p.peek(1) == "," || p.peek(1) == "=") return false;
    return p.is("public") || p.is("private") || p.is("protected") || p.is("published") || p.is("strict");
}

static Type* aggregate(Parser& p, At named, Kind k, bool packed) {
    At keyword = p.next();
    At id = named ? named : keyword;
    Type* type = nullptr;
    if (named) {
        Symbol* old = p.scope->local(named->text());
        if (old && old->role == Role::Type) old = old->type_variant(false);
        if (old && old->role == Role::Type && old->type->kind == k && !old->type->members
            && k != Kind::Record && !p.is(";")) {
            type = old->type;
            old->at = id;
            type->at = id;
            type->completed_at = ++p.c.declaration_order;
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
            if (p.instance && p.instance->declaration->at == named) p.instance->identify(type);
        }
    }
    type->packed = packed;
    type->alignment = packed ? 1 : keyword->mode.alignment;
    if ((k == Kind::Class || k == Kind::Interface) && p.is(";")) {
        type->completed_at = UINT32_MAX;
        return type;
    }
    type->members = p.c.scope(p.scope);
    type->members->owner = type;
    type->defining = true;
    if (k == Kind::Helper) {
        p.expect("helper");
        if (p.take("(")) {
            At name = p.pos;
            type->parent_helper = lookup_type(p);
            if (type->parent_helper->kind != Kind::Helper) error(*name, "expected a parent helper type");
            p.expect(")");
        }
        p.expect("for");
        type->base = lookup_type(p);
        Kind target = type->base->kind;
        if (target == Kind::Helper || target == Kind::ClassRef || target == Kind::Forward)
            error(*id, "type '" + display_type(type->base) + "' cannot be extended by a helper");
        bool object = target == Kind::Class || target == Kind::Interface;
        if (keyword->text() == "record" ? object : keyword->text() == "class" && target != Kind::Class)
            error(*id, "invalid target for a " + keyword->text() + " helper");
        // A child helper extends the same type, or a descendant of it.
        if (type->parent_helper) {
            if (keyword->text() == "record" && keyword->mode.delphi) error(*id, "a record helper cannot have a parent helper");
            Type* extended = type->parent_helper->base;
            if (!same_storage(type->base, extended) && !inherits(type->base, extended) &&
                type->base->alias_of != extended)
                error(*id, "helper must extend '" + display_type(extended) + "' or a descendant");
        }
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
    type->object_type = keyword->text() == "object";
    if (k == Kind::Class || k == Kind::Interface || type->object_type) {
        if (k != Kind::Interface && p.take("sealed")) type->sealed = true;
        else p.take("abstract");
        if (p.take("(")) {
            auto ancestor = [&]() {
                At name = p.pos;
                Type* t = lookup_type(p);
                if ((t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members)
                    error(*name, "incomplete ancestor type '" + name->spelling() + "'", t->at, "forward declaration");
                return t;
            };
            Type* parent = ancestor();
            if ((parent->kind != k && !(k == Kind::Class && parent->kind == Kind::Interface)) ||
                parent->object_type != type->object_type) error(*id, "invalid ancestor type");
            if (parent->sealed) error(*id, "cannot inherit from sealed type '" + display_type(parent) + "'");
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
        if (visibility(p)) {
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
        if (p.take("const")) {
            constants(p, true);
            continue;
        }
        if (p.take("case")) {
            if (k == Kind::Helper) p.fail("a helper cannot add fields");
            variant_fields(p, type, -1, "end");
            p.expect("end");
            break;
        }
        bool class_member = p.take("class");
        if (p.take("property")) property(p, type, class_member);
        else if (routine_keyword(p.peek()) || (!p.pos->mode.delphi && p.is("generic") && p.peek(1) != ":" && p.peek(1) != ","))
            p.parse_routine(true, type, class_member);
        else if (class_member && (p.is("threadvar") || p.is("var"))) {
            bool threadvar = p.next()->text() == "threadvar";
            variables(p, threadvar, true);
        } else if (class_member) p.fail("expected class member");
        else if (k == Kind::Helper) p.fail("a helper cannot add fields");
        else {
            p.take("var");
            field_group(p, type, -1, "end");
        }
    }
    type->defining = false;
    if (type->object_type) {
        type->has_vmt = type->base && type->base->has_vmt;
        bool needs_table = std::ranges::any_of(type->methods, [](Routine* r) {
            return r->is_virtual || r->constructor || r->destructor;
        });
        if (needs_table && !type->has_vmt) {
            auto* table = p.c.define(type->members, nullptr, Role::Field, p.b.metaclass, "$vmt");
            table->cpp = "vmt";
            type->fields.push_back(table);
            type->has_vmt = true;
        }
    }
    complete_types(type->members);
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
    if (is("type") && peek(1) == "helper" && (peek(2) == "for" || peek(2) == "(")) {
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

namespace decl {

// A section inside a class also ends at a visibility or member keyword.
static bool more_members(Parser& p, bool member) {
    if (!more_declarations(p)) return false;
    return !member || !(visibility(p) || p.is("property") || p.is("case"));
}

static void constants(Parser& p, bool member) {
    if (!more_members(p, member)) p.fail("expected constant declaration");
    while (more_members(p, member)) {
        if (member && p.peek(1) != "=" && p.peek(1) != ":") break;
        At id = p.ident();
        Type* t = p.take(":") ? p.parse_type() : nullptr;
        p.expect("=");
        if (t) {
            if (t->defining) error(*id, "incomplete type '" + display_type(t) + "'");
            Symbol* sym = p.c.define(p.scope, id, Role::Const, t);
            sym->typed_const = true;
            sym->readonly = !id->mode.writable_const;
            if (p.is(";")) p.fail("expected constant initializer");
            sym->init = p.initialize(t).code;
            if (member) static_storage(p, sym);
        } else {
            Expr value = p.constant_value();
            if (value.type == p.b.set && value.set_base(p.b.set) == p.b.untyped)
                error(*value.origin, "set constant requires compatible ordinal elements");
            Symbol* sym = p.c.define(p.scope, id, Role::Const, value.type);
            sym->value = std::move(value);
        }
        while (hint(p)) {}
        p.expect(";");
    }
}

static void variables(Parser& p, bool threadvar, bool member) {
    if (threadvar && p.proc) error(*p.pos, "thread variables must be global");
    if (!more_members(p, member)) p.fail("expected variable declaration");
    while (more_members(p, member)) {
        Vec<At> ids = names(p);
        p.expect(":");
        // Reserve the entire group before binding its type and
        // array bounds. Its initializer sees the completed type.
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
            sym->init = p.initialize(t).code;
        } else if (!member && p.take("absolute")) {
            if (ids.size() != 1) error(*ids[1], "absolute requires a single variable");
            At target = p.pos;
            Expr e = p.expression();
            if (e.storage == sym) error(*target, "absolute variable cannot refer to itself");
            String address;
            if (e.lvalue && e.storage) address = "&(" + e.code + ")";
            else if (e.constant && e.type->kind == Kind::Int) address = "(uintptr_t)(" + e.code + ")";
            else error(*target, "expected a fixed storage location for absolute");
            sym->absolute = true;
            sym->absolute_target = e.storage;
            sym->cpp = "(*(" + t->cpp + "*)" + address + ")";
        }
        while (hint(p)) {}
        p.expect(";");
        if (member) continue;
        if (p.take("cvar")) p.expect(";");
        if (p.take("external")) {
            if (ids.size() != 1 || p.proc || !sym->init.empty() || sym->absolute) p.fail("invalid external variable");
            external(p, ids.front(), sym->external_name, sym->library);
            sym->cpp = sym->external_name;
            p.expect(";");
        }
    }
}

} // namespace decl

void Parser::declarations(bool interface_only) {
    while (!done()) {
        if (decl::assertion(*this) || take(";")) continue;
        if (take("type")) {
            decl::type_section(*this);
        } else if (take("const") || take("resourcestring")) {
            decl::constants(*this, false);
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
