// MIT License, see LICENSE
#include "pascal/declarations.h"

namespace Ftl::Pascal {

namespace decl {

bool routine_keyword(StringView word) {
    return word == "procedure" || word == "function" || word == "constructor" || word == "destructor" || word == "operator";
}

static String operator_name(At at) {
    StringView name = at->text();
    for (auto op : {"+", "-", "*", "/", "=", "<>", "<", "<=", ">", ">=", "div", "mod", "and", "or", "xor", "not", "shl", "shr", ":=", "**", "><", "in"})
        if (name == op) return op;
    static const Pair<StringView, StringView> names[] = {
        {"add", "+"}, {"subtract", "-"}, {"multiply", "*"}, {"divide", "/"},
        {"intdivide", "div"}, {"modulus", "mod"}, {"equal", "="}, {"notequal", "<>"},
        {"lessthan", "<"}, {"lessthanorequal", "<="}, {"greaterthan", ">"}, {"greaterthanorequal", ">="},
        {"positive", "+"}, {"negative", "-"}, {"logicalnot", "not"}, {"bitwisenot", "not"},
        {"logicaland", "and"}, {"logicalor", "or"}, {"logicalxor", "xor"},
        {"bitwiseand", "and"}, {"bitwiseor", "or"}, {"bitwisexor", "xor"},
        {"leftshift", "shl"}, {"rightshift", "shr"}, {"in", "in"}, {"symmetricdifference", "><"}, {"implicit", ":="}, {"explicit", "explicit"},
        {"initialize", "initialize"}, {"finalize", "finalize"}, {"addref", "addref"}, {"copy", "copy"}
    };
    for (auto entry : names) if (name == entry.first) return String(entry.second);
    error(*at, "unsupported operator '" + at->spelling() + "'");
}

// Copy takes a source and destination. Other lifetime operators take only the target.
static void check_lifetime(Routine* r) {
    if (!r->owner || r->owner->kind != Kind::Record || r->owner->object_type)
        error(*r->at, "operator '" + r->operation + "' requires a record");
    usize count = r->params.size();
    bool copy = r->operation == "copy", valid = count == (copy ? 2 : 1);
    for (Param& param : r->params) valid &= param.type == r->owner && !param.def;
    if (valid && copy) valid = r->params[0].pass == Pass::ConstRef || r->params[0].pass == Pass::Const;
    if (valid) {
        // An out parameter would reset the record before the operator runs.
        Pass& target = r->params.back().pass;
        if (target == Pass::Out) target = Pass::Var;
        valid = target == Pass::Var;
    }
    if (!valid) error(*r->at, String("expected ") + (copy ? "a constref and " : "") + "a var parameter of the record type");
    if (r->result != nullptr && r->result->kind != Kind::Void) error(*r->at, "operator '" + r->operation + "' has no result");
}

static void check_operator(Parser& p, Routine* r) {
    const String& op = r->operation;
    if (op.empty()) return;
    if (r->lifetime) return check_lifetime(r);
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
        // Reject overloads that would redefine built-in operators.
        auto text = [](Type* t) { return t->text() || (t->array() && t->base->kind == Kind::Char); };
        bool numbers = (a->ordinal() || a->real()) && (b->ordinal() || b->real());
        bool power = op == "**"; // no built-in exponentiation
        if (!power && (numbers || (text(a) && text(b)) || (a->pointer() && (b->pointer() || b->kind == Kind::Int)) || a->kind == Kind::Set || b->kind == Kind::Set))
            error(*r->at, "operator requires a record or fixed array operand");
        if (!power) p.c.scalar_operators.insert(op);
        if (op == "=") p.c.scalar_operators.insert("<>");
    }
    if ((op == "=" || op == "<>" || op == "<" || op == "<=" || op == ">" || op == ">=") && r->result->kind != Kind::Bool)
        error(*r->at, "comparison operator must return Boolean");
    if (r->is_virtual || r->abstract || r->constructor || r->destructor || r->varargs)
        error(*r->at, "invalid operator directive");
}

Convention convention(StringView word) {
    if (word == "cdecl") return Convention::Cdecl;
    if (word == "stdcall") return Convention::Stdcall;
    if (word == "register") return Convention::Register;
    if (word == "pascal") return Convention::Pascal;
    if (word == "safecall") return Convention::Safecall;
    if (word == "cppdecl") return Convention::Cppdecl;
    if (word == "syscall") return Convention::Syscall;
    return Convention::Default;
}

} // namespace decl

Convention routine_convention(Parser& p) { return decl::convention(p.next()->text()); }

namespace decl {

void external(Parser& p, At id, String& name, String& library) {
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
        if (pos->kind == TK::Directive) {
            decide(pos);
            continue;
        }
        // A variant part inside a local record shares the record's end token.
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
        settle();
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
            // Bind defaults in declaration scope even if all callers supply the argument.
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
        "reintroduce", "final", "near", "far", "platform", "deprecated", "experimental", "unimplemented", "library"
    };
    return names.contains(word);
}

// Skip the generic routine without binding names.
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

// Only Delphi allows repeated constraints, which must match the declaration.
static void check_repeated(const Vec<Generic::Parameter>& body, const Generic& declared) {
    for (usize i = 0; i < body.size(); ++i) {
        const Range &a = body[i].constraint, &b = declared.parameters[i].constraint;
        if (!a) continue;
        bool same = body[i].at->mode.delphi && a.end - a.begin == b.end - b.begin;
        for (At x = a.begin, y = b.begin; same && x < a.end; ++x, ++y) same = x->text() == y->text();
        if (!same) error(*a.begin, "generic constraint differs from the declaration", declared.parameters[i].at, "declared here");
    }
}

void Parser::generic_routine(At start, At name, Type* owner, bool header, bool class_method) {
    auto parameters = generic_parameters();
    At signature = pos;
    if (start->text() == "constructor" || start->text() == "destructor")
        error(*name, "a constructor or destructor cannot have generic parameters");
    pos = start;
    header = skip_routine(header);
    Range tokens{start, pos};
    // The implementation may omit the declared parameter list.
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
    // Resolve the method's qualified owner, e.g. TOuter<T>.TInner.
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
                // Defer binding until specialization.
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
    Routine signature;
    Routine* r = &signature;
    r->at = name;
    r->instance = specialized;
    if (operation) r->operation = decl::operator_name(r->at);
    r->lifetime = r->operation == "initialize" || r->operation == "finalize" || r->operation == "addref" || r->operation == "copy";
    r->name = operation ? "$operator" + r->operation : r->at->text();
    r->owner = owner;
    r->class_method = class_method;
    r->is_static = r->is_overload = operation;
    r->constructor = keyword->text() == "constructor";
    r->destructor = keyword->text() == "destructor";
    if (class_method && (r->constructor || r->destructor)) {
        // Class constructors and destructors run at unit startup and shutdown.
        // Exclude them from instance overload resolution.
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
    if (header && owner && owner->kind != Kind::Helper && !r->at->mode.duplicate_locals) {
        for (const Param& param : r->params)
            if (auto* member = scope->visible_member(owner, param.name))
                error(*param.at, "duplicate identifier '" + param.at->spelling() + "'", member->at, "member declared here");
    }
    r->result = b.nothing;
    if (operation && pos->kind == TK::Id && peek(1) == ":") r->operator_result = ident()->text();
    if ((keyword->text() == "function" || operation) && take(":")) r->result = decl::signature_type(*this, true);
    if (operation && r->result == b.nothing && !r->lifetime) error(*r->at, "missing operator result type");
    scope = enclosing;
    // A routine directive may follow the signature or another directive directly.
    bool separated = take(";");
    At inline_at = nullptr, varargs_at = nullptr, abstract_at = nullptr;
    bool list = false;
    for (;;) {
        settle();
        // In a class or record with prefixed attributes the next bracket
        // starts a member declaration, even after an override directive.
        if (!list && separated && !(owner && header && pos->mode.prefixed_attributes)) list = take("[");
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
        else if (c.active_module && c.active_module->builtin && take("iocheck")) r->io_check = true;
        else if (is("varargs")) { varargs_at = next(); r->varargs = true; }
        else if (!owner && (is("public") || is("alias"))) {
            if (r->nested || specialized) fail("a public routine must be declared at unit scope");
            if (r->external) fail("an external routine cannot be public");
            bool alias = take("alias");
            if (alias) expect(":");
            else next();
            if (alias || take("name")) {
                if (!r->external_name.empty()) fail("duplicate routine alias");
                Expr e = expression();
                if (!e.literal || e.text.empty()) fail("expected a routine alias");
                r->external_name = e.text;
            }
        } else if (take("external")) {
            if (!r->external_name.empty()) fail("a routine alias cannot be external");
            if (r->nested) error(*r->at, "a nested routine cannot be external");
            r->external = true;
            decl::external(*this, r->at, r->external_name, r->library);
            if (!r->library.empty() && take("index")) {
                At at = pos;
                i64 index = ordinal();
                if (index < 0 || index > UINT16_MAX) error(*at, "external index must be in 0..65535");
                // FPC uses an ordinary symbol on Unix. Index zero keeps the declared name.
                if (index) r->external_name = "index_" + std::to_string(index);
            }
        } else if (owner && !owner->objc_name.empty() && take("message")) {
            if (pos->kind != TK::Text) fail("expected Objective-C selector");
            r->external_name = next()->text();
            if (r->external_name.empty() || usize(std::ranges::count(r->external_name, ':')) != r->params.size())
                error(*r->at, "Objective-C selector does not match the parameter list");
            r->external = true;
        } else if (decl::convention(peek()) != Convention::Default) {
            r->convention = decl::convention(next()->text());
        } else if (take("reintroduce") || take("final") || take("near") || take("far") || (separated && decl::hint(*this))) {
            // These directives do not change the calling sequence.
        } else {
            if (list) fail("expected a routine directive");
            if (!separated) fail("expected ';'");
            break;
        }
        if (list) {
            if (take(",")) continue;
            expect("]");
            list = false;
        }
        separated = take(";");
    }
    if (owner && !owner->objc_name.empty() && r->external_name.empty())
        error(*r->at, "Objective-C methods require a message selector");
    if (owner && owner->kind == Kind::Helper) {
        if (r->class_init) error(*r->at, "a helper cannot have a class constructor or destructor");
        if (header && owner->record_receiver()) {
            if (r->class_method && !r->is_static) error(*r->at, "a class method on a value helper must be static");
            if (r->constructor && (r->params.empty() || r->params.front().def))
                error(*r->at, "a value helper constructor requires a non-default parameter");
        }
        // Delphi accepts virtual here, but the call always binds statically.
        if ((r->is_virtual && !r->at->mode.delphi) || r->abstract || r->destructor)
            error(*r->at, "a helper method cannot be virtual, abstract or a destructor");
        r->is_virtual = r->is_override = false;
    }
    if (owner && header && owner->kind == Kind::Record && !owner->object_type && r->constructor && !r->class_init && r->params.empty())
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
    bool omitted_result = keyword->text() == "function" && r->result == b.nothing;
    r = c.declare(scope, std::move(signature), prototype, omitted_result);
    // The first declaration has the default arguments.
    if (prototype || !r->header) r->header = {keyword, pos};
    // Exclude specialization replays from source ranges used for cache keys.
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
    // Capture visibility at the definition, including declarations after a forward
    // but excluding later names in the enclosing scope.
    r->binding_limit = c.binding_limit();
    r->body = body.capture_body();
    pos = body.pos;
    expect(";");
    r->source = {keyword, pos};
    if (written && !proc) c.active_module->routines.push_back(r->source);
}

} // namespace Ftl::Pascal
