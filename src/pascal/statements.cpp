// MIT License, see LICENSE
#include "pascal/body.h"

namespace Ftl::Pascal {
namespace body {

struct Binder {
    Parser& p;

    Statement list(At begin = nullptr) {
        Statement s(begin ? Op::Block : Op::List, begin);
        while (!stop()) {
            if (p.take(";")) continue;
            s.parts.push_back(one());
            if (!stop()) p.expect(";");
        }
        return s;
    }

    bool stop() const {
        return p.done() || p.is("end") || p.is("until") || p.is("else") || p.is("except")
            || p.is("finally") || p.is("finalization");
    }

    void label(Statement& s, bool go) {
        At name = p.next();
        Symbol* sym = p.scope->lookup(name->text(), p.binding_limit);
        if (!sym || sym->role != Role::Label || sym->scope->routine != p.scope->routine)
            error(*name, "undeclared label '" + name->text() + "'");
        s.op = go ? Op::Goto : Op::Label;
        s.symbol = sym;
        s.at = name;
        if (!go) {
            p.expect(":");
            s.parts.push_back(one());
        }
    }

    Expr condition() {
        At at = p.pos;
        Expr value = p.expression(0, p.b.boolean);
        if (value.type && value.type->kind == Kind::Proc && !value.is_type) value = p.call(std::move(value), {});
        if (!value.type || value.type->kind != Kind::Bool || value.is_type)
            error(*at, "expected a Boolean condition");
        return value;
    }

    void leave(Statement& s) {
        s.op = Op::Exit;
        if (!p.take("(") || p.take(")")) return;
        Type* t = p.proc ? p.proc->result : nullptr;
        if (!t || t->kind == Kind::Void) error(*s.at, "Exit with a value requires a function");
        Expr value = p.expression(0, t);
        p.expect(")");
        auto* result = p.proc->scope->local("result");
        Expr cell(t, result->cpp, true);
        cell.sym = cell.storage = result;
        cell.origin = s.at;
        s.assign(p.assignment(std::move(cell), std::move(value)));
    }

    void loop_body(Statement& s, Symbol* counter) {
        // Var/out calls, intrinsics and assignments all see this restriction.
        struct Guard {
            Symbol* counter;
            ~Guard() { if (counter) counter->readonly = false; }
        };
        if (counter && counter->role == Role::Field) counter = nullptr;
        Guard guard{counter};
        if (counter) counter->readonly = true;
        s.parts.push_back(one());
    }

    String retain(Expr& value, bool ref, bool write = false) {
        String prefix;
        if (value.borrow) {
            value.code = p.capture(prefix, value, value.type, write ? value.target() : value.code, ref);
            value.write.clear();
            value.borrow.reset();
        }
        return prefix;
    }

    void enumerator(Statement& s, Expr var, Expr values, At at) {
        // Bind the implicit calls now so the emitted loop needs no lookup.
        Parser q(p.c, p.scope, at, at);
        q.binding_limit = p.binding_limit;
        auto member = [&](const Expr& value, const char* name) {
            if (!value.type || !value.type->member(name))
                error(*at, "missing enumerator member '" + String(name) + "'");
            return q.postfix(q.field(value, p.c.synthetic(name)));
        };
        s.op = Op::Enumerator;
        s.temp = p.fresh("ps_seq");
        Expr init = member(Expr(values.type, s.temp, true), "getenumerator");
        if (!init.type || (init.type->kind != Kind::Class && init.type->kind != Kind::Record))
            error(*at, "GetEnumerator must return an object or record");
        Expr cursor(init.type, s.temp + "_iter", true);
        Expr advance = member(cursor, "movenext");
        if (!advance.type || advance.type->kind != Kind::Bool) error(*at, "MoveNext must return Boolean");
        s.preparations.push_back(retain(values, values.lvalue &&
            (values.type->kind == Kind::Array || values.type->kind == Kind::Record)));
        s.args.push_back(std::move(values));
        s.args.push_back(std::move(init));
        s.args.push_back(std::move(advance));
        auto* counter = var.sym;
        s.assign(q.assignment(std::move(var), member(cursor, "current")));
        loop_body(s, counter);
    }

    void for_in(Statement& s, Expr var) {
        At at = p.pos;
        Expr values = p.expression();
        p.expect("do");
        p.access(var, Access::Write);
        Type* t = values.type;
        if (values.is_type) {
            if (!t->ordinal()) error(*at, "expected an ordinal type or enumerable value");
            if (t->kind == Kind::Enum) {
                i64 next = t->low;
                for (auto* entry : t->fields) {
                    if (entry->value.value < t->low || entry->value.value > t->high) continue;
                    if (entry->value.value != next)
                        error(*at, "cannot enumerate an enumeration with gaps");
                    next = i64(u64(next) + 1);
                }
            }
            Expr first = p.intrinsic("low", {values});
            Expr last = p.intrinsic("high", {values});
            return counted(s, std::move(var), std::move(first), std::move(last), at, at);
        }
        if (t->kind == Kind::Class || t->kind == Kind::Record)
            return enumerator(s, std::move(var), std::move(values), at);
        Parser q(p.c, p.scope, at, at);
        q.binding_limit = p.binding_limit;
        // A nonordinal constructor is an array. A fixed array variable
        // remains borrowed, but a constructor owns its managed elements.
        if (t == p.b.set && values.set_element == p.b.untyped && !values.items.empty()) {
            t = p.c.array(Kind::Array, var.type, 0, i64(values.items.size()) - 1);
            String items;
            for (auto& item : values.items) items += q.convert(std::move(item), var.type).code + ",";
            values = Expr(t, t->cpp + "{{" + items + "}}");
        }
        s.op = Op::Elements;
        s.temp = p.fresh("ps_seq");
        Expr element;
        if (t->kind == Kind::Set) {
            Type* member = values.set_base(p.b.set);
            if (member == p.b.untyped) error(*at, "set elements are incompatible with the loop variable");
            if (member) element = Expr(member, s.temp + "_i");
        } else if (t->array() || t->str()) {
            Type* item = t->str() ? (t->wide ? p.b.wch : p.b.ch) : t->base;
            element = Expr(item, s.temp + "_item", true);
        } else error(*at, "expected an enumerable value after 'in'");
        auto* counter = var.sym;
        s.preparations.push_back(retain(values, values.lvalue &&
            (values.type->kind == Kind::Array || values.type->kind == Kind::Record)));
        s.args.push_back(std::move(values));
        if (element.type) s.assign(q.assignment(std::move(var), std::move(element)));
        loop_body(s, counter);
    }

    void for_loop(Statement& s) {
        At at = p.pos;
        Expr var = p.expression(5);
        if (!var.writable()) error(*at, "expected a writable loop variable");
        if (p.take("in")) return for_in(s, std::move(var));
        p.expect(":=");
        Symbol* counter = var.sym;
        if (!counter || (counter->role != Role::Var && counter->role != Role::Result) || counter->threadvar ||
            (counter->scope->routine && counter->scope->routine != p.proc))
            error(*at, "for loop requires a simple local or global variable");
        if (counter->scope->routine)
            for (const auto& param : counter->scope->routine->params)
                if (param.name == counter->name && param.pass != Pass::Value)
                    error(*at, "a reference parameter cannot be a for loop counter");
        if (!var.type->ordinal()) error(*at, "for loop counter must have an ordinal type");
        At initial = p.pos;
        Expr first = p.expression(0, var.type);
        s.down = p.take("downto");
        if (!s.down) p.expect("to");
        At final = p.pos;
        Expr last = p.expression(0, var.type);
        p.expect("do");
        p.access(var, Access::Write);
        counted(s, std::move(var), std::move(first), std::move(last), initial, final);
    }

    Expr bound_value(Expr value, Type* t, At at) {
        if (t->kind == Kind::Char && value.type->str() && value.literal) value = p.convert(std::move(value), t);
        if (value.is_type || !compatible_ordinal(value.type, t))
            error(*at, "loop bound is incompatible with the counter type");
        if (value.constant) {
            i64 n = value.value;
            bool fits = t->uns ? (n >= 0 || value.type->uns) && u64(n) >= u64(t->low) && u64(n) <= u64(t->high)
                               : (n >= 0 || !value.type->uns) && n >= t->low && n <= t->high;
            if (!fits) error(*at, "constant loop bound is outside the counter's range");
        }
        return p.convert(std::move(value), t);
    }

    void counted(Statement& s, Expr var, Expr first, Expr last, At initial, At final) {
        s.op = Op::Counted;
        auto* counter = var.sym;
        Type* t = var.type;
        s.args.push_back(std::move(var));
        s.args.push_back(bound_value(std::move(first), t, initial));
        s.args.push_back(bound_value(std::move(last), t, final));
        loop_body(s, counter);
    }

    void with(Statement& s) {
        s.op = Op::With;
        s.temp = p.fresh("ps_with");
        usize depth = p.withs.size();
        do {
            At at = p.pos;
            Expr e = p.expression();
            if (!e.type || (e.is_type && e.type->kind != Kind::Class)
                || (e.type->kind != Kind::Record && e.type->kind != Kind::Class && e.type->kind != Kind::ClassRef
                           && e.type->kind != Kind::Interface))
                error(*at, "expected a record or object after 'with'");
            String local = s.temp + "_" + std::to_string(s.args.size());
            p.withs.push_back({p.scope, Expr(e.type, local, true)});
            p.withs.back().value.readonly = e.readonly;
            p.withs.back().value.is_type = e.is_type;
            s.preparations.push_back(retain(e, e.lvalue && e.type->kind == Kind::Record));
            s.args.push_back(std::move(e));
        } while (p.take(","));
        p.expect("do");
        s.parts.push_back(one());
        p.withs.resize(depth);
    }

    void choice(Statement& s) {
        s.op = Op::Case;
        CaseLabels labels(p);
        s.temp = labels.value;
        while (!labels.finished()) {
            Statement arm(Op::Arm);
            arm.args = labels.patterns();
            arm.parts.push_back(one());
            s.parts.push_back(std::move(arm));
            if (!labels.finished()) p.expect(";");
        }
        if (p.take("else") || p.take("otherwise")) {
            s.exhaustive = true;
            s.parts.push_back(list());
        } else s.exhaustive = labels.exhaustive();
        s.args.push_back(std::move(labels.selector));
        p.expect("end");
    }

    void protected_statement(Statement& s) {
        s.parts.push_back(list());
        if (p.take("finally")) {
            s.op = Op::Finally;
            s.parts.push_back(list());
        } else {
            s.op = Op::Except;
            p.expect("except");
            if (!p.is("on")) s.parts.push_back(list());
            else {
                while (p.take("on")) {
                    Statement handler(Op::Handler);
                    At name = nullptr;
                    if (p.peek(1) == ":") {
                        name = p.ident();
                        p.expect(":");
                    }
                    At at = p.pos;
                    Type* type = handler.match = p.parse_type();
                    if (type->kind != Kind::Class) error(*at, "exception handler requires a class type");
                    p.expect("do");
                    Scope* old = p.scope;
                    if (name) {
                        p.scope = p.c.scope(old);
                        handler.symbol = p.c.define(p.scope, name, Role::Var, type);
                        handler.symbol->declared_at = 0;
                    }
                    handler.parts.push_back(one());
                    p.scope = old;
                    s.parts.push_back(std::move(handler));
                    if (!p.is("end") && !p.is("else")) {
                        p.expect(";");
                        while (p.take(";")) {}
                    }
                }
                if (p.take("else")) s.parts.push_back(list());
            }
        }
        p.expect("end");
    }

    void simple(Statement& s) {
        At start = p.pos;
        Expr lhs = p.expression(5);
        if (p.take(":=")) {
            s.op = Op::Store;
            At rhs = p.pos;
            Expr value = p.expression(0, lhs.type);
            if (value.type == p.b.nothing) error(*rhs, "a procedure does not return a value");
            s.assign(p.assignment(std::move(lhs), std::move(value)));
            return;
        }
        if (p.is("+=") || p.is("-=") || p.is("*=") || p.is("/=")) {
            if (!lhs.writable()) error(*start, "expected writable target for compound assignment");
            s.op = Op::Update;
            Token op = *p.next();
            op.word = p.c.scanner.words.literal(StringView(op.text()).substr(0, 1));
            s.temp = p.fresh();
            Expr target(lhs.type, s.temp, true);
            Expr value = p.binary(&op, target, p.expression());
            p.access(lhs, Access::Update);
            s.preparations.push_back(retain(lhs, true, true));
            s.args.push_back(std::move(lhs));
            s.assign(p.assignment(std::move(target), std::move(value)));
            return;
        }
        if (!lhs.invoked && !lhs.is_type && lhs.type && lhs.type->kind == Kind::Proc)
            lhs = p.call(std::move(lhs), {});
        if (!lhs.invoked || lhs.is_type || lhs.code.empty())
            error(*start, "expected assignment or procedure call");
        s.op = Op::Call;
        s.args.push_back(std::move(lhs));
    }

    void dispatch(Statement& s) {
        if (p.take("if")) {
            s.op = Op::If;
            s.args.push_back(condition());
            p.expect("then");
            s.parts.push_back(one());
            if (p.take("else")) s.parts.push_back(one());
        } else if (p.take("while")) {
            s.op = Op::While;
            s.args.push_back(condition());
            p.expect("do");
            s.parts.push_back(one());
        } else if (p.take("repeat")) {
            s.op = Op::Repeat;
            s.parts.push_back(list());
            p.expect("until");
            s.args.push_back(condition());
        } else if (p.take("for")) for_loop(s);
        else if (p.take("case")) choice(s);
        else if (p.take("with")) with(s);
        else if (p.take("exit")) leave(s);
        else if (p.take("break")) s.op = Op::Break;
        else if (p.take("continue")) s.op = Op::Continue;
        else if (p.take("try")) protected_statement(s);
        else if (p.take("raise")) {
            if (stop() || p.is(";")) {
                s.op = Op::Reraise;
                return;
            }
            s.op = Op::Raise;
            At value = p.pos;
            Expr ex = p.expression();
            if (ex.is_type || !ex.type || ex.type->kind != Kind::Class)
                error(*value, "raise requires an exception object");
            s.args.push_back(std::move(ex));
        } else if (p.take("goto")) label(s, true);
        else if (p.peek(1) == ":") label(s, false);
        else simple(s);
    }

    Statement one() {
        if (stop() || p.is(";")) return {};
        At start = p.pos;
        if (p.take("begin")) {
            Statement group = list(start);
            p.expect("end");
            return group;
        }
        Statement s(Op::Empty, start);
        auto* old = p.uses_in_statement;
        p.uses_in_statement = &s.uses;
        dispatch(s);
        p.uses_in_statement = old;
        return s;
    }
};

} // namespace body

String Parser::statement_list() {
    auto root = body::Binder{*this}.list();
    body::analyze(root, proc);
    return body::lower(root);
}

String Parser::routine_body() {
    At begin = expect("begin");
    auto root = body::Binder{*this}.list(begin);
    expect("end");
    body::analyze(root, proc);
    if (c.import_accessors && proc && c.inline_uses && c.inline_uses->empty())
        proc->accessor_body = body::accessor(root, proc);
    return body::lower(root);
}

} // namespace Ftl::Pascal
