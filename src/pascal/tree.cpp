// MIT License, see LICENSE
#include "front/parser_impl.h"
#include "pascal/model.h"

namespace Ftl {
namespace {

// Cache parsed spellings for one program. The stream owns all node text
// until parsing finishes. A synthesized type spelling needs its own copy.
struct PascalTreeNames {
    struct Callee { Entry entry; u32 name; Vec<TArg> args; };
    UnorderedMap<const Pascal::Type*, Array<Type*, 2>> types; // T and T*
    StringMap<Type*> spelled;
    UnorderedMap<StringView, Callee> callees;
    UnorderedMap<StringView, usize> numbers; // token positions
};

// Run the same semantic checks as the C++ parser, in operand order.
struct PascalTree {
    using Node = Pascal::Node;
    using Code = Pascal::Code;
    using Op = Pascal::Op;

    Parser& p;
    const SrcLoc loc;
    PascalTreeNames& known;

    static StringView text(Code x) { return {x->text, x->length}; }

    usize tokenize(StringView text) {
        Vec<Token> tokens;
        lex_more(text, loc.line, p.lx_, tokens);
        for (Token& t : tokens) t.line = loc.line, t.col = loc.col;
        return p.append_tokens(tokens, tokens.back());
    }

    // Appending tokens can invalidate the parser's cached lookahead.
    template<class Read> auto parse(usize at, Read read) {
        usize back = exchange(p.pos_, at);
        p.peek_lim_ = 0;
        auto result = read();
        p.pos_ = back;
        p.peek_lim_ = 0;
        return result;
    }

    Type* type(StringView spelling) {
        auto it = known.spelled.find(spelling);
        if (it != known.spelled.end()) return it->second;
        Type* t = parse(tokenize(spelling), [&] { return p.type_name(); });
        known.spelled.emplace(spelling, t);
        return t;
    }
    Type* type(const Pascal::Type* of, bool pointer) {
        Type*& t = known.types[of][pointer];
        if (!t) t = pointer ? type(of->cpp + "*") : type(of->cpp);
        return t;
    }

    static u32 name(StringView s) { return interner().intern(s); }
    u32 name(Code x) {
        if (x->op == Op::Name) return name(*x->symbol);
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
            auto [it, added] = known.numbers.try_emplace(s);
            if (added) it->second = tokenize(s);
            return parse(it->second, [&] { return p.number_literal(); });
        }
        }
        if (s == "true" || s == "false") return p.int_lit(s == "true", bool_type, loc);
        if (s == "nullptr") return p.int_lit(0, nullptr_type, loc);
        return named(name(s), address);
    }

    Expr* named(u32 sym, bool address) {
        const Entry* e = find(sym);
        if (!e) fatal(loc, "undeclared name '{}' in a Pascal expression", interner().name(sym));
        if (e->kind == EntryKind::Template) {
            Vec<TArg> args;
            return p.fn_template_value(static_cast<TemplateDef*>(e->p), args, false, loc);
        }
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
        args.reserve(x->count - first);
        for (usize i = first; i < x->count; ++i) args.push_back(build((*x)[i]));
        return args;
    }

    // Building the arguments can invalidate entries in the symbol table.
    Expr* template_call(Code x, u32 sym, Entry entry, Vec<TArg>* given) {
        Vec<Expr*> args = arguments(x, 1);
        p.adl_ = true;
        p.adl_sym_ = sym;
        return p.call_overload_set(&entry, args, given, loc);
    }

    Expr* call(Code x) {
        Code callee = (*x)[0];
        if (x->detail == Node::Instance) {
            auto [it, added] = known.callees.try_emplace(text(callee));
            PascalTreeNames::Callee& c = it->second;
            if (added) c.args = parse(tokenize(text(callee)), [&] {
                c.name = p.next().sym;
                const Entry* entry = find(c.name);
                if (!entry || entry->kind != EntryKind::Template)
                    fatal(loc, "expected a function template for '{}'", text(callee));
                c.entry = *entry;
                return p.parse_template_arg_list(static_cast<TemplateDef*>(c.entry.p));
            });
            Vec<TArg> given = c.args;
            return template_call(x, c.name, c.entry, &given);
        }
        u32 sym = name(callee);
        const Entry* e = find(sym);
        if (!e) fatal(loc, "undeclared routine '{}' in a Pascal expression", interner().name(sym));
        if (e->kind == EntryKind::Template) return template_call(x, sym, *e, nullptr);
        if (e->kind == EntryKind::Type) return make(static_cast<Type*>(e->p), x, 1, false);
        if (e->kind != EntryKind::Func) {
            Expr* f = leaf(callee, false);
            return p.finish_call(f, arguments(x, 1), {loc, 0, false});
        }
        Func* f = static_cast<Func*>(e->p);
        Expr* r = p.fn_ref(f, loc);
        p.named_fn(f);
        bool helper = x->detail == Node::Function;
        return p.finish_call(r, arguments(x, 1), {loc, helper ? sym : 0, helper, true});
    }

    Expr* member(Code x) {
        u32 sym = x->length ? name(text(x)) : name(*x->symbol);
        Expr* e = build((*x)[0]);
        bool pointer = x->detail & Node::Pointer;
        bool prvalue = !pointer && e->ty->is_struct() && p.is_rvalue(e);
        if (pointer) e = p.finish_arrow(e, loc);
        const Vec<Type*> none;
        Parser::MemberSyntax syntax{loc, &none, prvalue, x->op == Op::Method};
        Parser::MemberNext then;
        Expr* r = p.finish_member(e, sym, syntax, then);
        if (!syntax.call) return r;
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

    Expr* build(Code x, bool address = false) {
        Expr* e = construct(x, address);
#ifdef FTL_CHECKED
        if (x->op == Op::Call && e->is_lvalue() && !(x->facts & Pascal::Fact::Stored))
            fatal(loc, "missing reference flag for {}", String(Pascal::cpp::leaf((*x)[0])));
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
            return p.finish_binary(Pascal::cpp::binary_kind(x), l, r, {loc, p.pos_, p.pos_, before, p.temps_.size()});
        }
        case Op::Field: case Op::Method: return member(x);
        case Op::Index: {
            Expr* e = build((*x)[0]);
            Override gt(p.no_gt_, false);
            Expr* i = build((*x)[1]);
            if (!e->ty->is_class()) return p.finish_subscript(e, i, loc);
            Vec<Expr*> operands{e, i};
            return p.finish_subscript(operands, loc);
        }
        case Op::Call: return call(x);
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
