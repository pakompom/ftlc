// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {
namespace {

// Only jumps that leave the protected block need forwarding. In particular,
// a Break in a loop *inside* a try must not run that try's cleanup yet.
enum class Jump { Leave, Break, Continue };
struct ProtectedBlock {
    String name;
    int loops;
    bool used[3] = {};
};

struct Statements {
    Parser& p;
    int loops = 0, handlers = 0;
    ProtectedBlock* block = nullptr;
    int finally_loops = -1;
    int region = 0, next_region = 0;
    int conditions = 0, result_writes = 0;
    bool simple_result = true, selector_result = false;
    struct Label {
        At first_use = nullptr;
        int region = 0;
        bool defined = false;
    };
    UnorderedMap<Symbol*, Label> labels;

    explicit Statements(Parser& parser) : p(parser) {}

    String label(bool go) {
        At name = p.next();
        Symbol* s = p.scope->lookup(name->text());
        if (!s || s->role != Role::Label || s->scope->routine != p.scope->routine)
            error(*name, "undeclared label '" + name->text() + "'");
        Label& state = labels[s];
        if (!state.first_use) {
            state.first_use = name;
            state.region = region;
        } else if (state.region != region) {
            error(*(go ? name : state.first_use), "goto crosses an exception block boundary");
        }
        if (go) return "goto " + s->cpp + ";\n";
        if (state.defined) error(*name, "duplicate label '" + name->text() + "'");
        state.defined = true;
        p.expect(":");
        return s->cpp + ":;\n" + one();
    }

    String finish(String code) const {
        for (const auto& [s, state] : labels)
            if (!state.defined) error(*state.first_use, "undefined label '" + s->name + "'");
        return code;
    }

    String condition() {
        At at = p.pos;
        Expr value = p.expression(0, p.b.boolean);
        if (value.type && value.type->kind == Kind::Proc && !value.is_type) value = p.call(value, {});
        if (!value.type || value.type->kind != Kind::Bool || value.is_type)
            error(*at, "expected a Boolean condition");
        return value.code;
    }

    bool stop() const {
        return p.done() || p.is("end") || p.is("until") || p.is("else") || p.is("except")
            || p.is("finally") || p.is("finalization");
    }

    String list() {
        String out;
        while (!stop()) {
            if (p.take(";")) continue;
            out += one();
            if (!stop()) p.expect(";");
        }
        return out;
    }

    String jump(Jump j, At at = nullptr) {
        if (!at) at = p.pos;
        if (finally_loops >= 0 && (j == Jump::Leave || finally_loops == loops))
            error(*at, "cannot jump out of a finally block");
        if (j != Jump::Leave && !loops) error(*at, "Break and Continue require a loop");
        if (block && (j == Jump::Leave || block->loops == loops)) {
            block->used[int(j)] = true;
            return "{" + block->name + "=" + std::to_string(int(j) + 1) + ";goto " + block->name + "_done;}\n";
        }
        if (j == Jump::Leave) return "goto ps_return;\n";
        return j == Jump::Break ? "break;\n" : "continue;\n";
    }

    String leave(At at) {
        String code;
        if (p.take("(") && !p.take(")")) {
            Type* t = p.proc ? p.proc->result : nullptr;
            if (!t || t->kind == Kind::Void) error(*at, "Exit with a value requires a function");
            Expr value = p.expression(0, t);
            p.expect(")");
            code = p.assignment(Expr(t, p.proc->scope->local("result")->cpp, true), value);
        }
        return "{" + code + jump(Jump::Leave, at) + "}\n";
    }

    String loop_body(Symbol* counter = nullptr) {
        // Mark the actual declaration so var/out calls and intrinsics see the
        // same restriction as assignments. Restore it on diagnostic recovery.
        struct Guard {
            Symbol* counter;
            ~Guard() { if (counter) counter->readonly = false; }
        };
        if (counter && counter->role == Role::Field) counter = nullptr;
        Guard guard{counter};
        if (counter) counter->readonly = true;
        ++loops;
        String body = one();
        --loops;
        return body;
    }

    String enumerator(const Expr& var, const Expr& values, At at) {
        // Resolve the implicit calls without consuming tokens in the loop body.
        Parser q(p.c, p.scope, at, at);
        auto member = [&](const Expr& value, const char* name) {
            if (!value.type || !value.type->member(name))
                error(*at, "missing enumerator member '" + String(name) + "'");
            return q.postfix(q.field(value, p.c.synthetic(name)));
        };
        String source = p.fresh(), iter = p.fresh();
        String out = values.type->kind == Kind::Record && values.lvalue ? "{auto& " : "{auto ";
        out += source + "=" + values.code + ";\n";
        Expr init = member(Expr(values.type, source, true), "getenumerator");
        if (!init.type || (init.type->kind != Kind::Class && init.type->kind != Kind::Record))
            error(*at, "GetEnumerator must return an object or record");
        out += "auto " + iter + "=" + init.code + ";\n";
        if (init.type->kind == Kind::Class) {
            String guard = p.fresh();
            out += "struct " + guard + "{PsObject* p;~" + guard + "(){ps_free(p);}} "
                + p.fresh() + "{(PsObject*)" + iter + "};\n";
        }
        Expr cursor(init.type, iter, true);
        Expr advance = member(cursor, "movenext");
        if (!advance.type || advance.type->kind != Kind::Bool) error(*at, "MoveNext must return Boolean");
        out += "while(" + advance.code + "){\n" + q.assignment(var, member(cursor, "current"));
        return out + loop_body(var.sym) + "}}\n";
    }

    String for_in(const Expr& var) {
        At at = p.pos;
        Expr values = p.expression();
        p.expect("do");
        Type* t = values.type;
        if (values.is_type) {
            if (!t->ordinal()) error(*at, "expected an ordinal type or enumerable value");
            return counted(var, p.intrinsic("low", {values}), p.intrinsic("high", {values}), false, at, at);
        }
        if (t->kind == Kind::Class || t->kind == Kind::Record) return enumerator(var, values, at);
        Parser q(p.c, p.scope, at, at);
        // Nonordinal constructors are arrays. Materialize the storage once so
        // iteration keeps the order and lifetime of its managed elements.
        if (t == p.b.set && values.set_element == p.b.untyped && !values.items.empty()) {
            t = p.c.array(Kind::Array, var.type, 0, i64(values.items.size()) - 1);
            String items;
            for (auto& item : values.items) items += q.convert(std::move(item), var.type).code + ",";
            values = Expr(t, t->cpp + "{{" + items + "}}");
        }
        String seq = p.fresh(), i = p.fresh();
        String out = (values.lvalue && t->kind == Kind::Array ? "{auto& " : "{auto ") + seq + "=" + values.code + ";\n";
        Expr element;
        if (t->kind == Kind::Set) {
            out += "for(int " + i + "=" + std::to_string(t->low) + ";" + i + "<=" + std::to_string(t->high)
                + ";++" + i + ")if(" + seq + ".has(" + i + ")){\n";
            Type* member = values.set_base(p.b.set);
            if (!member) return out + loop_body(var.sym) + "}}\n"; // empty set
            if (member == p.b.untyped)
                error(*at, "set elements are incompatible with the loop variable");
            element = Expr(member, i);
        } else if (t->array() || t->str()) {
            out += "for(long long " + i + "=0;" + i + "<" + seq + ".size();++" + i + "){\n";
            Type* item = t->str() ? (t->wide ? p.b.wch : p.b.ch) : t->base;
            element = Expr(item, seq + "[" + i + "]", true);
        } else error(*at, "expected an enumerable value after 'in'");
        out += q.assignment(var, element);
        return out + loop_body(var.sym) + "}}\n";
    }

    String for_loop() {
        At at = p.pos;
        Expr var = p.expression(5);
        if (!var.writable()) error(*at, "expected a writable loop variable");
        if (p.take("in")) return for_in(var);
        p.expect(":=");
        Symbol* s = var.sym;
        if (!s || (s->role != Role::Var && s->role != Role::Result) || s->threadvar ||
            (s->scope->routine && s->scope->routine != p.proc))
            error(*at, "for loop requires a simple local or global variable");
        if (s->scope->routine)
            for (const auto& param : s->scope->routine->params)
                if (param.name == s->name && param.pass != Pass::Value)
                    error(*at, "a reference parameter cannot be a for loop counter");
        if (!var.type->ordinal()) error(*at, "for loop counter must have an ordinal type");
        At initial = p.pos;
        Expr first = p.expression(0, var.type);
        bool down = p.take("downto");
        if (!down) p.expect("to");
        At final = p.pos;
        Expr last = p.expression(0, var.type);
        p.expect("do");
        return counted(var, first, last, down, initial, final);
    }

    Expr bound_value(Expr value, Type* t, At at) {
        if (t->kind == Kind::Char && value.type->str() && value.literal) value = p.convert(value, t);
        if (value.is_type || !compatible_ordinal(value.type, t))
            error(*at, "loop bound is incompatible with the counter type");
        if (value.constant) {
            i64 n = value.value;
            bool fits = t->uns ? (n >= 0 || value.type->uns) && u64(n) >= u64(t->low) && u64(n) <= u64(t->high)
                               : (n >= 0 || !value.type->uns) && n >= t->low && n <= t->high;
            if (!fits) error(*at, "constant loop bound is outside the counter's range");
        }
        return p.convert(value, t);
    }

    String counted(const Expr& var, Expr first, Expr last, bool down, At first_at, At last_at) {
        Type* t = var.type;
        first = bound_value(first, t, first_at);
        last = bound_value(last, t, last_at);
        // Evaluate both bounds once, in source order. Test one past the end
        // with unsigned arithmetic so Continue shares a single back edge.
        // Only assign the visible counter on entry to a real iteration.
        String lo = p.fresh(), hi = p.fresh(), i = p.fresh(), next = p.fresh();
        String bound = t == p.b.ch ? "unsigned char" : t->cpp;
        String u = t->bytes > 4 ? "uint64_t" : "uint32_t";
        String step = down ? "-1" : "+1";
        String out = "{" + bound + " " + lo + "=" + first.code + ";" + bound + " " + hi + "=" + last.code
            + ";if(" + lo + (down ? ">=" : "<=") + hi + "){auto& " + i + "=" + var.target() + ";"
            + u + " " + next + "=(" + u + ")" + lo + ";do{" + i + "=(" + t->cpp + ")" + next + ";\n";
        out += loop_body(var.sym);
        return out + "}while((" + next + "=(" + u + ")(" + bound + ")" + i + step + ")!=(" + u + ")" + hi
            + step + ");}}\n";
    }

    String with() {
        String out = "{\n";
        usize depth = p.withs.size();
        do {
            At at = p.pos;
            Expr e = p.expression();
            if (!e.type || (e.is_type && e.type->kind != Kind::Class)
                || (e.type->kind != Kind::Record && e.type->kind != Kind::Class && e.type->kind != Kind::ClassRef
                           && e.type->kind != Kind::Interface))
                error(*at, "expected a record or object after 'with'");
            // A class expression holds the pointer at entry even if its
            // original variable is reassigned. A record instead aliases it.
            String local = p.fresh();
            out += e.lvalue && e.type->kind == Kind::Record ? "auto& " : "auto ";
            out += local + "=" + e.code + ";\n";
            p.withs.emplace_back(e.type, local, true);
            p.withs.back().readonly = e.readonly;
            p.withs.back().is_type = e.is_type;
        } while (p.take(","));
        p.expect("do");
        out += one();
        p.withs.resize(depth);
        return out + "}\n";
    }

    String choice() {
        CaseLabels labels(p);
        String out = "{" + labels.capture();
        bool first = true;
        while (!labels.finished()) {
            String condition = labels.condition();
            // An if chain preserves Break/Continue targeting an outer loop.
            out += first ? "if(" : "else if(";
            first = false;
            out += condition + "){\n" + one() + "}\n";
            if (!labels.finished()) p.expect(";");
        }
        if (p.take("else") || p.take("otherwise")) {
            if (!first) out += "else ";
            out += "{\n" + list() + "}\n";
        }
        p.expect("end");
        return out + "}\n";
    }

    String except_handler(const String& ex) {
        ++handlers;
        String out;
        if (p.is("on")) {
            while (p.take("on")) {
                At name = nullptr;
                if (p.peek(1) == ":") {
                    name = p.ident();
                    p.expect(":");
                }
                At at = p.pos;
                Type* type = p.parse_type();
                if (type->kind != Kind::Class) error(*at, "exception handler requires a class type");
                p.expect("do");
                out += "if(ps_is(" + ex + ".object,&" + type->tag + "_vmt)){\n";
                Scope* old = p.scope;
                if (name) {
                    p.scope = p.c.scope(old);
                    Symbol* var = p.c.define(p.scope, name, Role::Var, type);
                    out += type->cpp + " " + var->cpp + "=(" + type->cpp + ")" + ex + ".object;\n";
                }
                out += one();
                p.scope = old;
                out += "}else ";
                if (!p.is("end") && !p.is("else")) {
                    p.expect(";");
                    while (p.take(";")) {}
                }
            }
            if (p.take("else")) out += "{\n" + list() + "}\n";
            else out += "{throw;}\n";
        } else out = list();
        --handlers;
        return out;
    }

    String protected_statement() {
        ProtectedBlock here{p.fresh("ps_flow"), loops};
        ProtectedBlock* outer = block;
        int old_region = region;
        region = ++next_region;
        block = &here;
        String body = list();
        block = outer;
        region = ++next_region;
        String ex = p.fresh();
        String before, after;
        for (int j = 0; j < 3; ++j) {
            if (!here.used[j]) continue;
            before = "int " + here.name + "=0;\n";
            after += "if(" + here.name + "==" + std::to_string(j + 1) + "){" + jump(Jump(j)) + "}\n";
        }
        String finish = after.empty() ? "" : here.name + "_done:;\n";
        String code = "try{\n" + body + "}catch(PsException& " + ex + "){\n";
        if (p.take("finally")) {
            // Pin a pending exception while executing the *same* cleanup for
            // normal completion, nonlocal control flow and exception unwinds.
            String pending = p.fresh(), active = p.fresh();
            before += "std::exception_ptr " + pending + "; PsException* " + active + "=nullptr;\n";
            code += active + "=&" + ex + ";" + pending + "=std::current_exception();\n"
                + "}catch(...){" + pending + "=std::current_exception();}\n" + finish
                + "PsExceptionScope " + p.fresh() + "(" + active + ");\n";
            int old = finally_loops;
            finally_loops = loops;
            code += list();
            finally_loops = old;
            code += "if(" + pending + ")std::rethrow_exception(" + pending + ");\n";
        } else {
            p.expect("except");
            code += "PsExceptionScope " + p.fresh() + "(&" + ex + ");\n";
            code += except_handler(ex) + "}\n" + finish;
        }
        p.expect("end");
        region = old_region;
        return "{\n" + before + code + after + "}\n";
    }

    String simple() {
        At start = p.pos;
        Expr lhs = p.expression(5);
        if (p.take(":=")) {
            At rhs = p.pos;
            Expr value = p.expression(0, lhs.type);
            if (lhs.sym && lhs.sym->role == Role::Result) {
                ++result_writes;
                selector_result = value.demand.selector;
            } else simple_result = false;
            if (value.type == p.b.nothing) error(*rhs, "a procedure does not return a value");
            if (lhs.writable() && lhs.sym && lhs.sym == value.sym && !lhs.effect && !value.effect &&
                lhs.sym->role != Role::Property && lhs.code == value.code)
                warn_at(Warn::SelfAssign, *start, "'" + lhs.sym->at->spelling() + "' is assigned to itself");
            return p.assignment(std::move(lhs), std::move(value)) + "\n";
        }
        if (p.is("+=") || p.is("-=") || p.is("*=") || p.is("/=")) {
            simple_result = false;
            if (!lhs.writable()) error(*start, "expected writable target for compound assignment");
            Token op = *p.next();
            op.word = p.c.scanner.literal(StringView(op.text()).substr(0, 1));
            String ref = p.fresh();
            Expr target(lhs.type, ref, true);
            Expr value = p.binary(&op, target, p.expression());
            return "{auto& " + ref + "=" + lhs.target() + ";" + p.assignment(target, value) + "}\n";
        }
        if (!lhs.invoked && !lhs.is_type && lhs.type && lhs.type->kind == Kind::Proc) lhs = p.call(lhs, {});
        if (!lhs.invoked || lhs.is_type || lhs.code.empty())
            error(*start, "expected assignment or procedure call");
        return lhs.code + ";\n";
    }

    String dispatch() {
        At start = p.pos;
        if (p.take("begin")) {
            String body = list();
            p.expect("end");
            return "{\n" + body + "}\n";
        }
        if (p.take("if")) {
            ++conditions;
            String cond = condition();
            p.expect("then");
            String out = "if(" + cond + "){\n" + one() + "}\n";
            if (p.take("else")) out += "else{\n" + one() + "}\n";
            return out;
        }
        if (p.proc && p.proc->inline_hint && (p.is("while") || p.is("repeat") || p.is("for") ||
            p.is("exit") || p.is("try") || p.is("raise") || p.is("goto") || p.is("case"))) simple_result = false;
        if (p.take("while")) {
            String cond = condition();
            p.expect("do");
            return "while(" + cond + "){\n" + loop_body() + "}\n";
        }
        if (p.take("repeat")) {
            ++loops;
            String body = list();
            --loops;
            p.expect("until");
            return "do{\n" + body + "}while(!(" + condition() + "));\n";
        }
        if (p.take("for")) return for_loop();
        if (p.take("case")) return choice();
        if (p.take("with")) return with();
        if (p.take("exit")) return leave(start);
        if (p.take("break")) return jump(Jump::Break, start);
        if (p.take("continue")) return jump(Jump::Continue, start);
        if (p.take("try")) return protected_statement();
        if (p.take("raise")) {
            if (p.proc && p.proc->no_return && !region)
                error(*start, "unprotected raise is not allowed in a noreturn routine");
            if (stop() || p.is(";")) {
                if (!handlers) error(*start, "bare raise requires an exception handler");
                return "throw;\n";
            }
            At value = p.pos;
            Expr ex = p.expression();
            if (ex.is_type || !ex.type || ex.type->kind != Kind::Class)
                error(*value, "raise requires an exception object");
            return "throw PsException((PsObject*)(" + ex.code + "));\n";
        }
        if (p.take("goto")) return label(true);
        if (p.peek(1) == ":") return label(false);
        return simple();
    }

    String one() {
        if (stop() || p.is(";")) return ";\n";
        At start = p.pos;
        String out = dispatch();
        if (start->file) return "\n#line " + std::to_string(start->line) + " " + quoted(*start->file) + "\n" + out;
        return out;
    }
};

} // namespace

String Parser::statement() {
    Statements s(*this);
    return s.finish(s.one());
}
String Parser::statement_list() {
    Statements s(*this);
    return s.finish(s.list());
}

String Parser::routine_body() {
    expect("begin");
    Statements s(*this);
    String body = s.finish(s.list());
    expect("end");
    // A scalar inline whose alternatives both assign the result has a
    // saved result slot in the caller's Delphi argument preparation.
    if (proc && proc->inline_hint && !proc->no_inline && !proc->owner && s.simple_result &&
        (proc->result->ordinal() || proc->result->real()))
        proc->saved_selector = (s.conditions == 1 && s.result_writes == 2) ||
            (s.conditions == 0 && s.result_writes == 1 && s.selector_result);
    return "{\n" + body + "}\n";
}

} // namespace Ftl::Pascal
