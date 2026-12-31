// MIT License, see LICENSE
#include "front/parser_impl.h"
#include "pascal/model.h"

namespace Ftl {
namespace {

// Results of parsing the C++ spelling of a type, callee or number once.
struct PascalTreeNames {
    struct Callee { Entry entry; u32 name; Vec<TArg> args; };
    UnorderedMap<uptr, Type*> types; // by Pascal type, plus one for a pointer to it
    StringMap<Type*> spelled;
    StringMap<Callee> callees;
    StringMap<u32> names;
    StringMap<usize> numbers; // position of the token
};

// Builds expressions with the parser's own semantic actions, in the order in
// which it would reach them. Only the syntax is skipped.
struct PascalTree {
    using Node = Pascal::Node;
    using Code = Pascal::Code;
    using Op = Pascal::Op;

    Parser& p;
    const SrcLoc loc;
    PascalTreeNames& known;

    static StringView text(Code x) { return {x->text, x->length}; }

    // Read the text at its own position, then return to the current one.
    template<class Read> auto parse(StringView text, Read read) {
        Vec<Token> tokens;
        lex_more(text, loc.line, p.lx_, tokens);
        for (Token& t : tokens) t.line = loc.line, t.col = loc.col;
        usize at = p.append_tokens(tokens, tokens.back()), back = exchange(p.pos_, at);
        p.peek_lim_ = 0;
        auto result = read(at);
        p.pos_ = back;
        p.peek_lim_ = 0;
        return result;
    }

    Type* type(StringView spelling) {
        Type*& t = known.spelled[String(spelling)];
        if (!t) t = parse(spelling, [&](usize) { return p.type_name(); });
        return t;
    }
    Type* type(const Pascal::Type* of, bool pointer) {
        Type*& t = known.types[uptr(of) | uptr(pointer)];
        if (!t) t = type(of->cpp + (pointer ? "*" : ""));
        return t;
    }

    u32 name(StringView s) {
        u32& sym = known.names[String(s)];
        if (!sym) sym = interner().intern(s);
        return sym;
    }
    u32 name(Code x) {
        if (x->op == Op::Name && !x->length) return name(*x->symbol);
        if (x->op == Op::Routine) return name(*x->routine);
        return name(text(x));
    }
    template<class Named> static u32 name(const Named& x) {
        if (!x.cxx_name) x.cxx_name = interner().intern(x.cpp);
        return x.cxx_name;
    }

    const Entry* find(u32 sym) {
        if (p.pending(sym)) p.need_decl(sym);
        return p.lookup(sym);
    }

    Expr* leaf(Code x, bool address) { return x->op == Op::Text ? leaf(text(x), address) : named(name(x), address); }

    Expr* leaf(StringView s, bool address) {
        switch (s[0]) {
        case '&': return p.finish_unary(Tok::Amp, leaf(s.substr(1), true), {loc});
        case '*': return p.finish_unary(Tok::Star, leaf(s.substr(1), false), {loc});
        case '-': return p.finish_unary(Tok::Minus, leaf(s.substr(1), false), {loc});
        case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8': case '9': {
            auto [it, added] = known.numbers.try_emplace(String(s));
            if (added) it->second = parse(s, [](usize at) { return at; });
            usize back = exchange(p.pos_, it->second);
            p.peek_lim_ = 0;
            Expr* e = p.number_literal();
            p.pos_ = back;
            p.peek_lim_ = 0;
            return e;
        }
        }
        if (s == "true" || s == "false") return p.int_lit(s == "true", bool_type, loc);
        if (s == "nullptr") return p.int_lit(0, nullptr_type, loc);
        return named(name(s), address);
    }

    Expr* named(u32 sym, bool address) {
        const Entry* e = find(sym);
        if (!e) fatal(loc, "undeclared name '{}' in a Pascal expression", interner().name(sym));
        if (e->kind == EntryKind::Template) return parse(interner().name(sym), [&](usize) { return p.unary_operand(); });
        if (e->kind == EntryKind::EnumConst) return p.enum_const_lit(*e, loc);
        if (e->kind == EntryKind::Func) {
            Func* f = static_cast<Func*>(e->p);
            p.deduce_ret_now(f);
            Expr* r = p.fn_ref(f, loc);
            p.named_fn(f);
            return r;
        }
        if (e->kind != EntryKind::Var) fatal(loc, "'{}' is not a value", interner().name(sym));
        Var* v = static_cast<Var*>(e->p);
        i64 value = e->depth ? e->value : 0;
        if (!e->depth) {
            Entry copy = *e;
            p.check_declared(sym, &copy, loc);
        }
        return address && v->const_init ? p.use_var(v, loc) : p.var_value(v, loc, value);
    }

    Expr* number(Code x) {
        i64 v = x->value;
        const Pascal::Type& t = *x->type;
        if (t.kind == Pascal::Kind::Bool) return p.int_lit(v != 0, bool_type, loc);
        if (t.kind == Pascal::Kind::Char) return p.int_lit(i8(v), char_type, loc);
        if (t.bytes == 8) return p.int_lit(v, ullong_type, loc);
        if (t.uns) return p.int_lit(u32(v), uint_type, loc);
        if (v >= 0) return p.int_lit(v, int_type, loc);
        return p.finish_unary(Tok::Minus, p.int_lit(-v, int_type, loc), {loc});
    }

    Expr* list(Code x) {
        Expr* e = p.mk(ExprKind::InitList, void_type, loc);
        for (Code item : *x) {
            Expr* value = build(item);
            e->args().push_back(value);
        }
        return e;
    }

    Vec<Expr*> arguments(Code x, usize first) {
        Override gt(p.no_gt_, false);
        Override qualified(p.qualified_call_, false);
        Vec<Expr*> args;
        for (usize i = first; i < x->count; ++i) args.push_back(build((*x)[i]));
        return args;
    }

    Expr* call(Code x) {
        Code callee = (*x)[0];
        if (callee->op == Op::Text && callee->detail == Node::Instance) {
            auto [it, added] = known.callees.try_emplace(String(text(callee)));
            PascalTreeNames::Callee& c = it->second;
            if (added) parse(text(callee), [&](usize) {
                c.name = p.next().sym;
                c.entry = *find(c.name);
                c.args = p.parse_template_arg_list(static_cast<TemplateDef*>(c.entry.p));
                return true;
            });
            Vec<Expr*> args = arguments(x, 1);
            p.adl_ = true;
            p.adl_sym_ = c.name;
            Vec<TArg> given = c.args;
            return p.call_overload_set(&c.entry, args, &given, loc);
        }
        u32 sym = name(callee);
        const Entry* e = find(sym);
        if (!e) fatal(loc, "undeclared routine '{}' in a Pascal expression", interner().name(sym));
        if (e->kind == EntryKind::Template) {
            Entry entry = *e;
            Vec<Expr*> args = arguments(x, 1);
            p.adl_ = true;
            p.adl_sym_ = sym;
            return p.call_overload_set(&entry, args, nullptr, loc);
        }
        if (e->kind == EntryKind::Type) return make(static_cast<Type*>(e->p), x, 1, false);
        if (e->kind != EntryKind::Func) {
            Expr* f = leaf(callee, false);
            return p.finish_call(f, arguments(x, 1), {loc, 0, false});
        }
        Func* f = static_cast<Func*>(e->p);
        Expr* r = p.fn_ref(f, loc);
        p.named_fn(f);
        bool helper = callee->op == Op::Text;
        return p.finish_call(r, arguments(x, 1), {loc, helper ? sym : 0, helper, true});
    }

    Expr* member(Expr* e, u32 sym, bool pointer, bool call) {
        bool of_prvalue = !pointer && e->ty->is_struct() && p.is_rvalue(e);
        if (!call) {
            Type* s = !pointer ? e->ty : e->ty->kind == TypeKind::Ptr ? e->ty->base : nullptr;
            u32 off;
            const VBase* via = nullptr;
            const Field* f = s && s->is_class() && s->sd->complete && !s->sd->lazy && !p.lib_base_type(s)
                ? p.find_field(s, sym, &off, &via) : nullptr;
            if (f && !via && (s->sd->bases.empty() || !p.field_needs_lookup(s, f, sym))) {
                if (pointer) e = p.deref(e, loc);
                p.qualified_call_ = false;
                p.check_member_access(e->ty, sym, loc);
                return p.field_of(e, off, f, e->xvalue || (!pointer && p.is_rvalue(e)), nullptr);
            }
        }
        if (pointer) e = p.finish_arrow(e, loc);
        const Vec<Type*> none;
        Parser::MemberNext then;
        return p.finish_member(e, sym, {loc, &none, of_prvalue, call}, then);
    }

    Expr* method(Code x) {
        u32 sym = name(text(x));
        Expr* e = build((*x)[0]);
        const Vec<Type*> none;
        Parser::MemberSyntax syntax{loc, &none, e->ty->is_struct() && p.is_rvalue(e), true};
        Parser::MemberNext then;
        Expr* r = p.finish_member(e, sym, syntax, then);
        Vec<Expr*> args = arguments(x, 1);
        if (then == Parser::MemberNext::Call) return p.finish_member_call(e, sym, std::move(args), syntax);
        return p.finish_call(r, std::move(args), {loc, 0, false});
    }

    Expr* make(Type* t, Code x, usize first, bool braces) {
        Vec<Expr*> args = arguments(x, first);
        Expr* list = nullptr;
        if (braces) {
            list = p.mk(ExprKind::InitList, void_type, loc);
            for (Expr* a : args) list->args().push_back(a);
        }
        if (t->is_class()) return p.finish_class_cast(t, args, list, false, loc);
        return list ? p.scalar_list_cast(t, list, loc) : p.scalar_functional_cast(t, args, loc);
    }

    static ExprKind binary(u8 index) {
        using enum ExprKind;
        // In the order of cpp::operators.
        static constexpr ExprKind kinds[] = {Mul, Div, Rem, Add, Sub, Shl, Shr, Lt, Gt, Le, Ge, Eq, Ne,
                                             BitAnd, BitXor, BitOr, LogAnd, LogOr};
        return kinds[index];
    }

    Expr* build(Code x, bool address = false) {
        Expr* e = construct(x, address);
#ifdef FTL_CHECKED
        if (x->op == Op::Call && e->is_lvalue() && !(x->facts & Pascal::Fact::Stored))
            fatal(loc, "{} returns a reference that Pascal doesn't expect", String(Pascal::cpp::leaf((*x)[0])));
#endif
        return e;
    }

    Expr* construct(Code x, bool address) {
        switch (x->op) {
        case Op::Text: case Op::Name: case Op::Routine: return leaf(x, address);
        case Op::Number: return number(x);
        case Op::Literal: {
            Expr* data = p.finish_unary(Tok::Amp, named(name(text(x)), true), {loc});
            Type* t = type(x->detail & Node::Wide ? "const PsWide*" : "const PsStr*");
            return p.finish_unary(Tok::Star, p.finish_cast(t, data, loc), {loc});
        }
        case Op::Cast: {
            Type* t = x->type ? type(x->type, x->detail & Node::Pointer) : type(text(x));
            return p.finish_cast(t, build((*x)[0]), loc);
        }
        case Op::Deref: return p.finish_unary(Tok::Star, build((*x)[0]), {loc});
        case Op::Address: return p.finish_unary(Tok::Amp, build((*x)[0], true), {loc});
        case Op::Not: return p.finish_unary(Tok::Bang, build((*x)[0]), {loc});
        case Op::Complement: return p.finish_unary(Tok::Tilde, build((*x)[0]), {loc});
        case Op::Negate: return p.finish_unary(Tok::Minus, build((*x)[0]), {loc});
        case Op::Binary: {
            Expr* l = build((*x)[0]);
            usize before = p.temps_.size();
            Expr* r = build((*x)[1]);
            return p.finish_binary(binary(x->detail), l, r, {loc, p.pos_, p.pos_, before, p.temps_.size()});
        }
        case Op::Field: {
            u32 sym = x->length ? name(text(x)) : name(*x->symbol);
            return member(build((*x)[0]), sym, x->detail & Node::Pointer, false);
        }
        case Op::Index: {
            Expr* e = build((*x)[0]);
            Override gt(p.no_gt_, false);
            Expr* i = build((*x)[1]);
            if (!e->ty->is_class()) return p.finish_subscript(e, i, loc);
            Vec<Expr*> operands{e, i};
            return p.finish_subscript(operands, loc);
        }
        case Op::Call: return call(x);
        case Op::Method: return method(x);
        case Op::Make: return make(type(x->type, false), x, 0, x->detail & Node::Braces);
        case Op::List: return list(x);
        default: fatal(loc, "unsupported operation in a Pascal expression");
        }
    }
};

} // namespace

Expr* Parser::tree_expr(const Token& t) {
    if (!tree_names_) tree_names_ = new PascalTreeNames;
    auto* root = static_cast<const Pascal::Node*>(lx_.trees[usize(t.ival)]);
    return PascalTree{*this, t.loc(), *tree_names_}.build(root);
}

} // namespace Ftl
