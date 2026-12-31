// MIT License, see LICENSE
#include "pascal/body.h"

namespace Ftl::Pascal {
namespace body {

struct Binder {
    Parser& p;

    Statement list(At begin = nullptr) {
        Statement s(begin ? Op::Block : Op::List, begin);
        Scope* outer = p.scope;
        while (!stop()) {
            if (p.take(";")) continue;
            if (p.pos->mode.delphi && (p.is("var") || p.is("const"))) {
                if (p.scope == outer) p.scope = block_scope();
                declare(s);
            } else s.parts.push_back(one());
            if (!stop()) p.expect(";");
        }
        p.scope = outer;
        return s;
    }

    // Inline declarations are block-scoped even in unit initialization code.
    Scope* block_scope() {
        Scope* s = p.c.scope(p.scope);
        s->routine = p.proc;
        return s;
    }

    Symbol* local(At name, Type* type) {
        if (type == p.b.nothing || type == p.b.untyped || type->kind == Kind::Open)
            error(*name, "a variable cannot have this type");
        Symbol* sym = p.c.define(p.scope, name, Role::Var, type);
        sym->declared_at = 0;
        return sym;
    }

    Type* inferred(const Expr& value, At at) {
        Type* t = value.is_type ? nullptr : p.c.value_type(value);
        if (!t) error(*at, "cannot infer a type from this value");
        return t;
    }

    Expr initial_value(Type* type) {
        Expr value = p.expression(0, type);
        // Infer the result type by implicitly calling a bare routine.
        if (!type && value.bare_routine()) value = p.call(std::move(value), {});
        return value;
    }

    Statement variable(At name, Type* type, Expr* value) {
        Statement s(Op::Declare, name);
        s.symbol = local(name, type);
        if (!value) return s;
        auto* old = p.uses_in_statement;
        p.uses_in_statement = &s.uses;
        Expr target(type, cpp::name(s.symbol), true);
        target.sym = target.storage = s.symbol;
        target.origin = name;
        s.assign(p.assignment(std::move(target), std::move(*value), p.pos - 1));
        p.uses_in_statement = old;
        return s;
    }

    void declare(Statement& block) {
        bool constant = p.next()->text() == "const";
        Vec<At> names{p.ident()};
        while (!constant && p.take(",")) names.push_back(p.ident());
        Type* type = p.take(":") ? p.parse_type() : nullptr;
        if (constant) p.expect("=");
        if (!constant && !p.take(":=")) {
            if (!type) p.fail("expected a type or an initial value");
            for (At name : names) block.parts.push_back(variable(name, type, nullptr));
            return;
        }
        if (names.size() > 1) error(*names[1], "only one variable can have an initial value");
        At at = p.pos;
        Expr value = initial_value(type);
        if (constant && !type && value.is_constant()) {
            auto* sym = p.c.define(p.scope, names[0], Role::Const, value.type);
            sym->declared_at = 0;
            sym->value = std::make_unique<Stored>(std::move(value));
            return;
        }
        if (!type) type = inferred(value, at);
        block.parts.push_back(variable(names[0], type, &value));
        if (constant) block.parts.back().symbol->readonly = true;
    }

    bool stop() const {
        return p.done() || p.is("end") || p.is("until") || p.is("else") || p.is("except")
            || p.is("finally") || p.is("finalization");
    }

    void label(Statement& s, bool go) {
        At name = p.next();
        Symbol* sym = p.scope->lookup(name->text(), p.binding_limit);
        Routine* routine = p.proc && !p.proc->main ? p.proc : nullptr;
        if (!sym || sym->role != Role::Label || sym->scope->routine != routine)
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
        if (value.type == p.b.variant && !value.is_type) value = p.convert(std::move(value), p.b.boolean);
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
        auto* result = p.proc->result_var;
        Expr cell(t, cpp::name(result), true);
        cell.sym = cell.storage = result;
        cell.origin = s.at;
        s.assign(p.assignment(std::move(cell), std::move(value), p.pos - 1));
    }

    void loop_body(Statement& s, Symbol* counter) {
        // Enforce read-only access even for intrinsics and var/out arguments.
        struct Guard {
            Symbol* counter;
            ~Guard() { if (counter) counter->readonly = false; }
        };
        if (counter && counter->role == Role::Field) counter = nullptr;
        Guard guard{counter};
        if (counter) counter->readonly = true;
        s.parts.push_back(one());
    }

    // Infer the type of an inline loop variable from the element type.
    using Target = std::function<Expr(Type*)>;

    void enumerator(Statement& s, const Target& target, Expr values, At at) {
        // Resolve enumerator methods before lowering.
        Parser q(p.c, p.scope, at, at);
        q.binding_limit = p.binding_limit;
        auto member = [&](const Expr& value, const char* name) {
            At id = p.c.synthetic(name, at);
            if (!value.type || !q.scope->member(value.type, id, q.binding_limit))
                error(*at, "missing enumerator member '" + String(name) + "'");
            return q.postfix(q.field(value, id));
        };
        s.op = Op::Enumerator;
        s.temp = p.fresh_name("ps_seq");
        if (values.lvalue) cpp::expose(values.code);
        Expr init = member(Expr(values.type, s.temp, true), "getenumerator");
        if (!init.type || (init.type->kind != Kind::Class && init.type->kind != Kind::Record && init.type->kind != Kind::Interface))
            error(*at, "GetEnumerator must return an object, record or interface");
        Expr cursor(init.type, s.temp + "_iter", true);
        Expr advance = member(cursor, "movenext");
        if (!advance.type || advance.type->kind != Kind::Bool) error(*at, "MoveNext must return Boolean");
        s.args.push_back(std::move(values));
        s.args.push_back(std::move(init));
        s.args.push_back(std::move(advance));
        Expr current = member(cursor, "current");
        Expr var = target(current.type);
        auto* counter = var.sym;
        s.assign(q.assignment(std::move(var), std::move(current), at));
        loop_body(s, counter);
    }

    void for_in(Statement& s, const Target& target) {
        At at = p.pos;
        Expr values = p.expression();
        p.expect("do");
        Type* t = values.type;
        if (values.is_type) {
            if (!t->ordinal()) error(*at, "expected an ordinal type or enumerable value");
            if (t->kind == Kind::Enum) {
                i64 next = t->low;
                for (auto* entry : t->fields) {
                    if (entry->value->value < t->low || entry->value->value > t->high) continue;
                    if (entry->value->value != next)
                        error(*at, "cannot enumerate an enumeration with gaps");
                    next = i64(u64(next) + 1);
                }
            }
            Expr first = p.intrinsic("low", {values});
            Expr last = p.intrinsic("high", {values});
            return counted(s, target(t), std::move(first), std::move(last), at, at);
        }
        if (t->kind == Kind::Class || t->kind == Kind::Record || t->kind == Kind::Interface)
            return enumerator(s, target, std::move(values), at);
        Parser q(p.c, p.scope, at, at);
        q.binding_limit = p.binding_limit;
        // Construct an array for nonordinal elements. The temporary owns its
        // managed elements, while fixed array variables are borrowed.
        if (t == p.b.set && values.set_element == p.b.untyped && !values.rest->items.empty()) {
            Type* item_type = target(p.c.value_type(values.rest->items[0])).type;
            t = p.c.array(Kind::Array, item_type, 0, i64(values.rest->items.size()) - 1);
            Vec<Code> items;
            for (auto& item : values.rest.edit().items) items.push_back(q.convert(std::move(item), item_type).code);
            values = Expr(t, cpp::braces(t, {cpp::list(items)}));
        }
        s.op = Op::Elements;
        s.temp = p.fresh_name("ps_seq");
        if (values.lvalue) cpp::expose(values.code);
        Expr element;
        if (t->kind == Kind::Set) {
            Type* member = values.set_base(p.b.set);
            if (member == p.b.untyped) error(*at, "set elements are incompatible with the loop variable");
            if (member) element = Expr(member, s.temp + "_i");
        } else if (t->array() || t->str()) {
            Type* item = t->str() ? (t->wide ? p.b.wch : p.b.ch) : t->base;
            element = Expr(item, s.temp + "_item", true);
        } else error(*at, "expected an enumerable value after 'in'");
        Expr var = target(element.type);
        auto* counter = var.sym;
        s.args.push_back(std::move(values));
        if (element.type) s.assign(q.assignment(std::move(var), std::move(element), at));
        loop_body(s, counter);
    }

    void for_loop(Statement& s) {
        At at = p.pos;
        if (at->mode.delphi && p.take("var")) {
            // Scope the inline variable to the loop.
            Scope* outer = p.scope;
            p.scope = block_scope();
            At name = p.ident();
            Type* type = p.take(":") ? p.parse_type() : nullptr;
            Statement loop(Op::Empty, s.at);
            auto target = [&](Type* element) -> Expr {
                if (s.parts.empty()) {
                    if (!type && !element) error(*name, "cannot infer the type of the loop variable");
                    s.parts.push_back(variable(name, type ? type : element, nullptr));
                }
                Symbol* sym = s.parts[0].symbol;
                Expr var(sym->type, cpp::name(sym), true);
                var.sym = var.storage = sym;
                var.origin = name;
                return var;
            };
            if (p.take("in")) for_in(loop, target);
            else {
                p.expect(":=");
                counting(loop, target, type, name);
            }
            p.scope = outer;
            s.op = Op::Block;
            loop.uses = std::move(s.uses);
            s.parts.push_back(std::move(loop));
            return;
        }
        Expr var = p.expression(5, nullptr, Designator::Target);
        if (!var.writable()) error(*at, "expected a writable loop variable");
        auto target = [&](Type*) {
            p.access(var, Access::Write);
            return var;
        };
        if (p.take("in")) return for_in(s, target);
        p.expect(":=");
        Symbol* counter = var.sym;
        if (!counter || (counter->role != Role::Var && counter->role != Role::Result) || counter->threadvar ||
            (counter->frame() && counter->frame() != p.proc))
            error(*at, "for loop requires a simple local or global variable");
        if (counter->frame())
            for (const auto& param : counter->frame()->params)
                if (param.name == counter->name && param.pass != Pass::Value)
                    error(*at, "a reference parameter cannot be a for loop counter");
        counting(s, target, var.type, at);
    }

    void counting(Statement& s, const Target& target, Type* t, At at) {
        At initial = p.pos;
        Expr first = p.expression(0, t);
        if (!t) t = inferred(first, initial);
        if (!t->ordinal()) error(*at, "for loop counter must have an ordinal type");
        s.down = p.take("downto");
        if (!s.down) p.expect("to");
        At final = p.pos;
        Expr last = p.expression(0, t);
        p.expect("do");
        counted(s, target(t), std::move(first), std::move(last), initial, final);
    }

    Expr bound_value(Expr value, Type* t, At at) {
        if (value.type == p.b.variant && !value.is_type) value = p.convert(std::move(value), t);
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
        s.temp = p.fresh_name("ps_with");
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
            if (e.lvalue && e.type->kind == Kind::Record) cpp::expose(e.code);
            s.args.push_back(std::move(e));
        } while (p.take(","));
        p.expect("do");
        s.parts.push_back(one());
        p.withs.resize(depth);
    }

    void choice(Statement& s) {
        s.op = Op::Case;
        CaseLabels labels(p);
        s.temp = cpp::leaf(labels.value);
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
                        p.scope = block_scope();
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
        Expr lhs = p.expression(5, nullptr, Designator::Target);
        if (p.take(":=")) {
            s.op = Op::Store;
            At rhs = p.pos;
            Expr value = p.expression(0, lhs.type);
            if (value.type == p.b.nothing) error(*rhs, "a procedure does not return a value");
            // A following directive can change the mode before the next token.
            s.assign(p.assignment(std::move(lhs), std::move(value), p.pos - 1));
            return;
        }
        if (p.is("+=") || p.is("-=") || p.is("*=") || p.is("/=")) {
            if (!p.pos->mode.c_operators) p.fail("'" + p.pos->text() + "' requires {$COPERATORS ON}");
            if (!lhs.writable() && !lhs.writable_bits())
                error(*start, "expected writable target for compound assignment");
            s.op = Op::Update;
            Token op = *p.next();
            op.word = p.c.scanner.words.literal(StringView(op.text()).substr(0, 1));
            s.temp = p.fresh_name();
            Expr target(lhs.type, s.temp, true);
            if (lhs.packed_bits) {
                target.code = cpp::place(cpp::query(target.code, "get"), target.code);
                target.packed_bits = lhs.packed_bits;
                target.lvalue = false;
            }
            Expr value = p.binary(&op, target, p.expression());
            p.access(lhs, Access::Update);
            s.args.push_back(std::move(lhs));
            s.assign(p.assignment(std::move(target), std::move(value), p.pos - 1));
            return;
        }
        if (!lhs.invoked && !lhs.is_type && lhs.type && lhs.type->kind == Kind::Proc)
            lhs = p.call(std::move(lhs), {});
        if (!lhs.invoked || lhs.is_type || !lhs.code)
            error(*start, "expected assignment or procedure call");
        s.op = Op::Call;
        s.args.push_back(std::move(lhs));
    }

    // Break, Continue and Exit are System routines. They can be shadowed.
    bool control(Statement& s) {
        bool qualified = p.is("system") && p.peek(1) == ".";
        StringView name = p.peek(qualified ? 2 : 0);
        if (name != "exit" && name != "break" && name != "continue") return false;
        if (p.pos[qualified ? 2 : 0].kind != TK::Id) return false;
        At first = p.pos;
        for (const auto& receiver : p.withs)
            if (p.scope->member(receiver.value.type, first, p.binding_limit)) return false;
        if (qualified) {
            ++p.pos;
            if (p.unit_qualifier(first) != &p.c.system) {
                p.pos = first;
                return false;
            }
        } else if (p.scope->lookup(first->text(), p.binding_limit, nullptr, false, first->mode.multi_helpers)) return false;
        ++p.pos;
        if (name == "exit") leave(s);
        else s.op = name == "break" ? Op::Break : Op::Continue;
        return true;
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
        else if (control(s)) return;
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
            if (p.take("at")) {
                s.args.push_back(p.convert(p.expression(0, p.b.ptr), p.b.ptr));
                if (p.take(",")) s.args.push_back(p.convert(p.expression(0, p.b.ptr), p.b.ptr));
            }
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

String Parser::lowered(body::Statement& root) {
    Scheduler order(c.temporary, false);
    body::schedule(root, order);
    // FTLC can read the body of a nested routine more than once.
    return body::write(root, proc, lines, proc && !proc->nested && !proc->anonymous ? c.trees : nullptr);
}

String Parser::statement_list() {
    auto root = body::Binder{*this}.list();
    body::analyze(root, proc);
    return lowered(root);
}

String Parser::routine_body() {
    At begin = expect("begin");
    auto root = body::Binder{*this}.list(begin);
    expect("end");
    body::analyze(root, proc);
    if (c.import_accessors && proc && proc->held.empty() && c.inline_uses && c.inline_uses->empty())
        proc->accessor_body = body::accessor(root, proc);
    lines = {begin->file, u32(begin->line)};
    return lowered(root);
}

} // namespace Ftl::Pascal
