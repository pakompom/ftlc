// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

CaseLabels::CaseLabels(Parser& parser) : p(parser), value(p.fresh()) {
    At at = p.pos;
    selector = p.expression();
    bool delphi = at->mode.delphi;
    Type* t = selector.type;
    if (!t || selector.is_type || !(t->ordinal() || (!delphi && t->str())))
        error(*at, delphi ? "case selector must be an ordinal value" : "case selector must be an ordinal or string value");
    if (t->kind == Kind::ShortString) selector = p.convert(selector, p.b.str);
    p.expect("of");
    if (finished() || p.is(";")) p.fail("expected case label");
}

String CaseLabels::capture() const {
    Type* t = selector.type;
    String cast = t->kind == Kind::Char && !t->wide ? "(unsigned char)" : "";
    return "auto " + value + "=" + cast + "(" + selector.code + ");\n";
}

bool CaseLabels::finished() const {
    return p.is("end") || p.is("else") || p.is("otherwise");
}

template <typename Key>
static void add_case_range(At at, OrderedMap<Key, Key>& intervals, Key lo, Key hi) {
    if (hi < lo) error(*at, "invalid case range");
    auto next = intervals.lower_bound(lo);
    if ((next != intervals.end() && next->first <= hi) ||
        (next != intervals.begin() && (--next)->second >= lo))
        error(*at, "duplicate case label");
    intervals.emplace(lo, hi);
}

String CaseLabels::condition(bool* matches) {
    Type* t = selector.type;
    auto label = [&]() {
        At at = p.pos;
        Expr e = p.expression(0, t);
        if (e.is_type || !(e.constant || e.literal)) error(*at, "expected constant case label");
        bool text = e.type->str() || e.type->kind == Kind::Char;
        if (!(compatible_ordinal(t, e.type) || (text && (t->str() || t->kind == Kind::Char))))
            error(*at, "incompatible case label type");
        e = p.convert(std::move(e), t);
        if (t->kind == Kind::Char && !t->wide) e.code = "(unsigned char)(" + e.code + ")";
        return e;
    };
    String condition;
    do {
        if (!condition.empty()) condition += "||";
        At at = p.pos;
        Expr lo = label();
        bool range = p.take("..");
        Expr hi = range ? label() : lo;
        if (t->ordinal()) {
            // Bias signed ordinals to retain their order as unsigned keys.
            u64 bias = t->uns ? 0 : u64{1} << 63;
            add_case_range(at, ordinals, u64(lo.value) ^ bias, u64(hi.value) ^ bias);
            if (matches && selector.constant) {
                u64 key = u64(selector.value) ^ bias;
                *matches |= (u64(lo.value) ^ bias) <= key && key <= (u64(hi.value) ^ bias);
            }
        } else {
            add_case_range(at, strings, lo.text, hi.text);
            if (matches && selector.literal) *matches |= lo.text <= selector.text && selector.text <= hi.text;
        }
        if (range) condition += "(" + value + ">=(" + lo.code + ")&&" + value + "<=(" + hi.code + "))";
        else condition += "(" + value + "==(" + lo.code + "))";
    } while (p.take(","));
    p.expect(":");
    return condition;
}

bool CaseLabels::exhaustive() const {
    Type* t = selector.type;
    if (!t->ordinal()) return false;
    u64 bias = t->uns ? 0 : u64{1} << 63;
    u64 next = u64(t->low) ^ bias, last = u64(t->high) ^ bias;
    for (const auto& [lo, hi] : ordinals) {
        if (lo != next) return false;
        if (hi == last) return true;
        next = hi + 1;
    }
    return false;
}

namespace expr {

static int precedence(At at) {
    if (at->escaped || at->kind == TK::Text) return -1;
    StringView op = at->text();
    if (op == "=" || op == "<>" || op == "<" || op == ">" || op == "<=" || op == ">=" ||
        op == "in" || op == "is") return 1;
    if (op == "+" || op == "-" || op == "or" || op == "xor" || op == "><") return 2;
    if (op == "*" || op == "/" || op == "div" || op == "mod" || op == "and" ||
        op == "shl" || op == "shr" || op == "as") return 3;
    return -1;
}

static Expr text(Builtins& b, const String& s) {
    if (s.size() == 1) {
        Expr e = ordinal_value(b.ch, u8(s[0]));
        e.text = s;
        return e;
    }
    Expr e(b.str, "PsStr(" + quoted(s) + "," + std::to_string(s.size()) + ")");
    e.literal = e.demand.constant = true;
    e.text = s;
    return e;
}

static Expr symbol(Symbol* s) {
    if (s->role == Role::Var) s->referenced = true;
    if (s->role == Role::Const && !s->typed_const) {
        Expr e = s->value;
        e.origin = nullptr; // diagnose at this use, not the constant's initializer
        e.array_constructor = false; // a named set has already acquired its element domain
        e.readonly = true;
        e.invoked = false;
        return e;
    }
    Expr e = s->value.type ? s->value : Expr(s->type, s->cpp);
    e.sym = s;
    e.is_type = s->role == Role::Type;
    e.lvalue = s->role == Role::Var || s->role == Role::Const || s->role == Role::Result;
    e.readonly = s->readonly;
    if (e.lvalue) e.storage = s;
    if (e.is_type) e.code = e.type->kind == Kind::Class ? "&" + e.type->tag + "_vmt" : e.type->cpp;
    if (e.lvalue && !e.type->real()) e.demand.score = 0x40;
    e.demand.extended = e.type->extended;
    return e;
}

static Expr member(Parser& p, Expr base, Symbol* sym, At at, Type* accessor = nullptr) {
    p.scope->require_access(sym, at, accessor);
    if (sym->composed) {
        // Composition exposes members with the visibility of "contains".
        // Its backing field can independently be strict private.
        Expr child = member(p, std::move(base), sym->composed, at, sym->scope->owner);
        return member(p, std::move(child), sym->composed->type->member(sym->name), at);
    }
    if (sym->role == Role::Type || sym->role == Role::Const) return symbol(sym);
    Type* owner = base.type;
    if (base.is_type && owner->kind == Kind::Class) owner = p.c.meta(owner);
    Expr e = symbol(sym);
    e.receiver = base.code;
    e.owner = owner;
    e.effect = base.effect;
    e.demand = base.demand;
    if (owner->kind == Kind::Record && base.readonly) e.readonly = true;
    if (sym->role == Role::Field) {
        if (base.is_type) p.fail("instance field requires an object");
        e.code = "(" + base.code + ")" + (owner->kind == Kind::Record ? "." : "->") + sym->cpp;
        e.lvalue = owner->kind != Kind::Record || base.lvalue;
        if (owner->kind == Kind::Record) e.storage = base.storage;
        e.demand.score |= 0x40;
        e.demand.extended = e.type->extended;
    }
    return e;
}

static Expr property(Parser& p, Expr e, const String& path, bool write, Expr* value = nullptr) {
    if (path.empty()) p.fail(write ? "property is read-only" : "property is write-only");
    Expr dest(e.owner, e.receiver, true);
    dest.readonly = e.readonly;
    for (usize start = 0; start < path.size();) {
        usize dot = path.find('.', start);
        dest = p.field(std::move(dest), p.c.synthetic(path.substr(start, dot - start)), e.sym->scope->owner);
        if (dot == String::npos) break;
        start = dot + 1;
    }
    if (dest.sym && dest.sym->role == Role::Routine) {
        if (value) e.items.push_back(*value);
        return p.call(std::move(dest), std::move(e.items));
    }
    if (!e.items.empty()) p.fail("expected an indexed property accessor");
    if (value) return Expr(p.b.nothing, "(" + dest.target() + "=" + p.convert(*value, dest.type).code + ")");
    return dest;
}

static Expr indexed(Parser& p, Expr e, Expr index) {
    Type* t = e.type;
    // In Delphi, p[i] for p: ^array[L..H] of T denotes p^[i].
    if (t->kind == Kind::Pointer && t->base->kind == Kind::Array) {
        e.code = "(*(" + e.code + "))";
        t = e.type = t->base;
        e.lvalue = true;
        e.readonly = false;
        e.sym = nullptr;
        e.storage = nullptr;
        e.demand.score |= 0x40;
    }
    if (index.is_type || !index.type->ordinal()) p.fail("expected an ordinal index");
    if (t->index ? !compatible_ordinal(index.type, t->index) : index.type->kind != Kind::Int)
        p.fail("incompatible index type");
    if (index.type->kind == Kind::Char && index.type->bytes == 1)
        index.code = "(unsigned char)(" + index.code + ")";
    bool fixed = t->kind == Kind::Array && e.sym && e.sym->role == Role::Var;
    String before;
    if (p.pos->mode.delphi_order && !index.constant && t->kind != Kind::Open) {
        if (t->array()) {
            i64 scale = delphi_stride(t->base);
            if (scale != 1 && scale != 2 && scale != 4 && scale != 8) index.demand.score |= 0x40;
            if (p.pos->mode.range_check && t->kind == Kind::Array) {
                index.demand.score |= 0x40;
                if (t->low >= -128 && t->high <= (t->low < 0 ? 127 : 255)) index.demand.score |= 4;
                if (index.type->bytes == 8) index.demand.score |= 0xc00;
            }
        }
        // An index can replace the array or pointer itself. Capture only
        // the index, then obtain the address of the selected element.
        if (!fixed && (e.effect || index.effect) && (e.lvalue || t->kind == Kind::Pointer) &&
            !left_first("[]", e.demand, index.demand)) {
            String temp = p.fresh();
            before = "(*({auto " + temp + "=(" + index.code + ");&(";
            index.code = temp;
        }
    }
    String sub = index.code;
    if (t->kind == Kind::Array && t->low != 0) sub = "((int64_t)(" + sub + ")-(" + std::to_string(t->low) + "))";
    if (t->str()) sub = "((int64_t)(" + sub + ")-1)";
    Type* elem = t->str() ? (t->wide ? p.b.wch : p.b.ch) : t->base;
    String root = "(" + e.code + ")";
    if (t == p.b.ptr) elem = p.b.u8, root = "((unsigned char*)" + root + ")";
    else if (!t->array() && !t->str() && t->kind != Kind::Pointer) p.fail("value is not indexable");
    bool indirect = t->kind == Kind::Pointer || t->kind == Kind::Dynamic;
    Expr r(elem, root + "[" + sub + "]", e.lvalue || indirect);
    if ((t->kind == Kind::Array || t->kind == Kind::ShortString) && index.constant) r.storage = e.storage;
    // A const dynamic array protects its handle, not the shared elements.
    // A fixed or open array parameter and a string protect their elements.
    r.readonly = e.readonly && !indirect;
    if (p.pos->mode.range_check && t->kind != Kind::Pointer) {
        String low = t->str() ? "1" : std::to_string(t->low);
        String args = "(" + root + "," + index.code + "," + low + ")";
        r.code = "ps_checked_at" + args;
        if (t->str()) r.write = "ps_checked_write" + args;
    }
    r.effect = e.effect || index.effect;
    if (fixed) r.demand.score = index.demand.score | 0x40;
    else r.demand = binary_demand("[]", e.demand, index.demand);
    r.demand.extended = elem->extended;
    if (t->str() && r.write.empty()) r.write = root + ".write(" + sub + ")";
    if (!before.empty()) {
        r.code = before + r.code + ");}))";
        if (!r.write.empty()) r.write = before + r.write + ");}))";
    }
    return r;
}

static Vec<Expr> arguments(Parser& p, StringView close, Expr* callee = nullptr) {
    Vec<Expr> args;
    if (p.take(close)) return args;
    do {
        Type* hint = nullptr;
        if (callee) {
            auto* s = callee->sym;
            const Vec<Param>* params = nullptr;
            if (s && s->routine) params = &s->routine->params;
            else if (callee->type->kind == Kind::Proc) params = &callee->type->params;
            if (params && args.size() < params->size()) hint = (*params)[args.size()].type;
            // Leave bare routines unresolved when any candidate accepts a
            // callback. The other actuals can decide the winning signature.
            if (s && s->routine) {
                for (auto* next = s->overload; next; next = next->overload) {
                    const auto& other = next->routine->params;
                    if (args.size() < other.size() && other[args.size()].type->kind == Kind::Proc) {
                        hint = other[args.size()].type;
                        break;
                    }
                }
            }
            if (callee->is_type) hint = callee->type;
        }
        const auto* sym = callee ? callee->sym : nullptr;
        bool intrinsic = sym && sym->role == Role::Intrinsic;
        Expr a = p.expression(0, hint);
        bool write = intrinsic && (sym->name == "write" || sym->name == "writeln");
        if (write && a.type->kind == Kind::Proc && !a.is_type)
            a = p.call(std::move(a), {});
        if (p.is(":")) {
            if (!write && !(intrinsic && sym->name == "str" && args.empty()))
                p.fail("formatting is only allowed in Write, WriteLn and the first argument of Str");
            if (write && args.empty() && a.type->cpp == "PsFile")
                p.fail("a file argument cannot have a field width");
            auto qualifier = [&](const char* name) {
                p.expect(":");
                At at = p.pos;
                Expr e = p.expression(0, p.b.i32);
                if (write && !e.is_type && e.type->kind == Kind::Proc)
                    e = p.call(std::move(e), {});
                if (e.is_type || e.type->kind != Kind::Int) error(*at, String(name) + " must be an integer");
                e = p.convert(std::move(e), p.b.i32);
                e.origin = at;
                return e;
            };
            auto format = std::make_shared<PrintFormat>();
            format->width = qualifier("field width");
            if (p.is(":")) {
                if (!a.type->real()) p.fail("only a real value accepts a precision");
                format->precision = qualifier("precision");
            }
            a.format = std::move(format);
        }
        args.push_back(std::move(a));
    } while (p.take(","));
    p.expect(close);
    return args;
}

static Type* choice_type(Parser& p, At at, Type* a, Type* b) {
    if (!a || a == b) return b;
    if (a->kind == Kind::Nil) return b;
    if (b->kind == Kind::Nil) return a;
    if (a->kind == Kind::Int && b->kind == Kind::Int) {
        if (a->uns == b->uns) return p.c.integer(max(a->bytes, b->bytes), a->uns);
        Type* s = a->uns ? b : a;
        Type* u = a->uns ? a : b;
        return s->bytes > u->bytes ? s : p.c.integer(min<i64>(8, u->bytes * 2), false);
    }
    if (a->real() && b->real()) return a->extended || (!b->extended && a->bytes >= b->bytes) ? a : b;
    if (a->real() && b->kind == Kind::Int) return a;
    if (b->real() && a->kind == Kind::Int) return b;
    if (compatible_ordinal(a, b)) return a->bytes >= b->bytes ? a : b;
    if ((a->str() || a->kind == Kind::Char) && (b->str() || b->kind == Kind::Char))
        return a->wide || b->wide ? p.b.wide : p.b.str;
    if (a->kind == Kind::Set && b->kind == Kind::Set) return p.b.set;
    if (a->kind == Kind::Pointer && b->kind == Kind::Pointer && a->base == b->base) return a;
    if (a->kind == b->kind && (a->kind == Kind::Class || a->kind == Kind::Interface))
        for (auto* x = a; x; x = x->base)
            for (auto* y = b; y; y = y->base)
                if (x == y) return x;
    error(*at, "incompatible types in conditional expression");
}

static Expr choice(Parser& p, Type* expected) {
    At at = p.pos;
    if (!at->mode.statement_expressions) p.fail("conditional expression requires modeswitch statementexpressions");
    struct Branch { String test; Expr value; };
    Vec<Branch> branches;
    Type* result = nullptr;
    auto branch = [&](String test) {
        At start = p.pos;
        Expr value = p.expression(0, expected);
        if (value.is_type || value.type == p.b.nothing) error(*start, "expected a value in conditional expression");
        result = choice_type(p, start, result, value.type);
        branches.push_back({std::move(test), std::move(value)});
    };
    String body;
    Expr selector;
    usize selected = ~usize(0);
    if (p.take("if")) {
        selector = p.expression(0, p.b.boolean);
        if (selector.type->kind != Kind::Bool || selector.is_type) error(*at, "expected a Boolean condition");
        if (selector.constant) selected = selector.value ? 0 : 1;
        p.expect("then");
        branch(selector.code);
        p.expect("else");
        branch({});
    } else {
        p.expect("case");
        CaseLabels labels(p);
        body = labels.capture();
        while (!labels.finished()) {
            bool matches = false;
            branch(labels.condition(&matches));
            if (matches) selected = branches.size() - 1;
            if (!labels.finished()) p.expect(";");
        }
        if (p.take("else") || p.take("otherwise")) {
            if (selected == ~usize(0) && (labels.selector.constant || labels.selector.literal))
                selected = branches.size();
            branch({});
            p.take(";");
        } else if (!labels.exhaustive()) p.fail("case expression is not exhaustive");
        p.expect("end");
        selector = std::move(labels.selector);
    }
    // Require constant values in all arms, even unreachable ones. Convert
    // every arm before folding so type errors there still get diagnosed.
    bool fold = p.constant_context && selected < branches.size();
    for (auto& arm : branches) {
        fold &= arm.value.is_constant();
        arm.value = p.convert(std::move(arm.value), result);
    }
    if (fold) return std::move(branches[selected].value);
    // Keep every branch's temporaries inside it. Evaluating either expression
    // before testing the selector would leak side effects from unchosen arms.
    Expr e(result, {});
    e.effect = selector.effect;
    e.demand = {selector.demand.score, result->extended};
    for (usize i = 0; i < branches.size(); ++i) {
        auto& arm = branches[i];
        if (i + 1 < branches.size()) body += "if(" + arm.test + ")";
        e.effect |= arm.value.effect;
        e.demand.score |= arm.value.demand.score;
        body += "return (" + arm.value.code + ");";
    }
    e.code = "([&]()->" + result->cpp + "{" + body + "}())";
    return e;
}

} // namespace expr

Expr Parser::lookup(At at) {
    const String& name = at->text();
    Scope* where = scope;
    bool qualified = false;
    if (is(".") && (name == "system" || c.units.contains(name) || peek(2) == ".") && !scope->lookup(name)) {
        if (Scope* unit = unit_qualifier(at)) {
            where = unit;
            at = ident();
            qualified = true;
        }
    }
    const String& id = at->text();
    if (!qualified) {
        for (usize i = withs.size(); i; --i) {
            const Expr& v = withs[i - 1];
            if (auto* s = scope->member(v.type, id)) return expr::member(*this, v, s, at);
        }
        // A function's own name on the left hand side is its result cell.
        if (!is("(")) {
            for (auto* s = scope; s && s->routine; s = s->parent) {
                if (s->routine->name == id && s->local("result")) return expr::symbol(s->local("result"));
                if (s->local(id)) break;
            }
        }
    }
    Symbol* sym = qualified ? where->qualified(id) : where->lookup(id);
    if (!sym && (!qualified || where == &c.system) && is_intrinsic(id))
        sym = c.define(&c.system, at, Role::Intrinsic, b.nothing);
    if (!sym) where->unknown(at, nullptr, qualified);
    if (sym->scope->owner && (sym->role == Role::Field || sym->role == Role::Property || sym->role == Role::Routine)) {
        Scope* frame = scope;
        while (frame && !frame->owner) frame = frame->parent;
        if (!frame) error(*at, "member requires an object");
        Expr self = frame->local("self") ? expr::symbol(frame->local("self")) : Expr(frame->owner, frame->owner->tag);
        return expr::member(*this, self, sym, at);
    }
    Expr e = expr::symbol(sym);
    // A direct floating load occupies no address register. Reaching an
    // enclosing frame or a by-reference argument does.
    if (e.lvalue && e.type->real() && sym->scope->routine) {
        if (sym->scope->routine != proc) e.demand.score |= 0x40;
        else for (const Param& p : proc->params)
            if (p.name == id && (p.pass == Pass::Var || p.pass == Pass::Out || p.pass == Pass::ConstRef))
                e.demand.score |= 0x40;
    }
    return e;
}

Expr Parser::field(Expr base, At name, Type* accessor) {
    if (!base.is_type && base.type == b.str && name->text() == "split") {
        expect("(");
        Expr sep = expression(0, b.ch);
        expect(")");
        if (sep.type->kind == Kind::Set && sep.items.size() == 1) {
            Expr item = std::move(sep.items.front());
            sep = std::move(item);
        }
        if (sep.type != b.ch) error(*name, "Split requires a single AnsiChar separator");
        Expr result(c.array(Kind::Dynamic, b.str), "ps_split(" + base.code + "," + sep.code + ")");
        result.effect = result.invoked = true;
        result.demand = call_demand({{base.demand}, {sep.demand}});
        return result;
    }
    if (base.type->kind == Kind::Pointer && base.type->base && base.type->base->kind == Kind::Record)
        base = Expr(base.type->base, "(*(" + base.code + "))", true);
    Symbol* sym = scope->member(base.type, name->text());
    if (!sym) scope->unknown(name, base.type);
    return expr::member(*this, std::move(base), sym, name, accessor);
}

i64 Parser::ordinal() {
    At at = pos;
    Expr e = expression();
    if (!e.constant || !e.type->ordinal()) error(*at, "expected an ordinal constant");
    return e.value;
}

Expr Parser::primary(Type* expected) {
    At at = pos;
    if (is("if") || is("case")) return expr::choice(*this, expected);
    if (is("type") && peek(1) == "of") {
        Type* t = parse_type();
        Expr e(t, t->cpp);
        e.is_type = true;
        return e;
    }
    if (take("(")) {
        Expr e = expression(0, expected);
        expect(")");
        return e;
    }
    if (take("[")) {
        Expr e(b.set, b.set->cpp + "{}");
        e.literal = true;
        bool has_range = false;
        u8 seen[32] = {};
        auto mark = [&](const Expr& lo, const Expr& hi) {
            if (!lo.constant || !hi.constant) return;
            for (int i = u8(lo.value); i <= u8(hi.value); ++i) {
                u8 bit = u8(1u << (i % 8));
                if ((seen[i / 8] & bit) && !e.duplicate_element) e.duplicate_element = lo.origin;
                seen[i / 8] |= bit;
            }
        };
        auto element = [&](const Expr& v) {
            if (v.is_type || !v.type->ordinal() || (e.set_element && !compatible_ordinal(e.set_element, v.type)))
                e.set_element = b.untyped;
            else if (!e.set_element) e.set_element = v.type;
            if (v.constant) return std::to_string(u8(v.value));
            if (v.type->kind == Kind::Char && !v.type->wide) return "(unsigned char)(" + v.code + ")";
            return v.code;
        };
        if (!take("]")) {
            do {
                auto item = expression();
                String first = element(item);
                if (take("..")) {
                    has_range = true;
                    auto last = expression();
                    if (!item.type->ordinal() || !last.type->ordinal()) fail("expected ordinal range");
                    mark(item, last);
                    e.code += ".add_range(" + first + "," + element(last) + ")";
                    e.literal &= last.constant;
                    e.effect |= last.effect;
                } else {
                    mark(item, item);
                    if (item.type->ordinal()) e.code += ".add(" + first + ")";
                    e.items.push_back(item);
                }
                e.literal &= item.constant;
                e.effect |= item.effect;
            } while (take(","));
            expect("]");
        }
        if (has_range && e.set_element == b.untyped)
            error(*at, "set range requires compatible ordinal elements");
        e.array_constructor = !has_range;
        if (e.literal) e.text.assign(reinterpret_cast<const char*>(seen), sizeof seen);
        return e;
    }
    if (take("not") || take("+") || take("-")) {
        Expr value = unary(at, expression(4));
        value.invoked = false;
        return value;
    }
    if (take("@")) {
        Expr e = primary(expected);
        e.address = true;
        return postfix(std::move(e), expected);
    }
    if (take("inherited")) {
        Scope* frame = scope;
        while (frame && !frame->owner) frame = frame->parent;
        if (!frame || !frame->owner->base || !frame->routine) error(*at, "inherited outside a derived method");
        auto* owner = frame->owner->base;
        Routine* current = frame->routine;
        bool named = pos->kind == TK::Id && !is("end") && !is("else") && !is("until");
        String id = named ? ident()->text() : current->name;
        Symbol* s = owner->member(id);
        if (!s) error(*at, "unknown inherited method '" + id + "'");
        Expr e = expr::member(*this, expr::symbol(frame->local("self")), s, at);
        e.inherited = true;
        if (named) return e;
        Vec<Expr> args;
        for (auto& param : current->params) args.push_back(expr::symbol(frame->local(param.name)));
        return call(e, std::move(args));
    }
    if (take("true")) return ordinal_value(b.boolean, 1);
    if (take("false")) return ordinal_value(b.boolean, 0);
    if (take("nil")) {
        Expr e(b.nil, "nullptr");
        e.numeric_address = true;
        return e;
    }
    if (at->kind == TK::Integer) {
        ++pos;
        u64 n = std::strtoull(at->text().c_str(), nullptr, 10);
        Type* t = n <= INT32_MAX ? b.i32 : n <= UINT32_MAX ? b.u32 : n <= INT64_MAX ? b.i64 : b.u64;
        return ordinal_value(t, i64(n));
    }
    if (at->kind == TK::Real) {
        ++pos;
        auto v = real_literal(at->text());
        if (v.top_exponent()) error(*at, "real literal out of range");
        Expr e(b.extended, real_code(v));
        e.real = v;
        e.literal = true;
        e.demand = {0, true, true};
        return e;
    }
    if (at->kind == TK::Text) {
        ++pos;
        return expr::text(b, at->text());
    }
    if (at->kind == TK::Id) return lookup(next());
    fail("expected expression");
}

Expr Parser::postfix(Expr e, Type* expected, bool inquiry) {
    bool address = e.address;
    e.address = false;
    for (;;) {
        bool routine = e.sym && (e.sym->role == Role::Routine || e.sym->role == Role::Intrinsic);
        if (e.sym && e.sym->role == Role::Property) {
            if (!e.sym->indices.empty()) {
                expect("[");
                e.items = expr::arguments(*this, "]");
            }
            if (is(":=")) return e;
            e = expr::property(*this, e, e.sym->reader, false);
            // Method-backed reads are calls and may be used for side effects.
            // An underlying field is never a var argument via its property.
            e.lvalue = false;
            continue;
        }
        // In "type of x(y)" only a callable x consumes the arguments.
        // Otherwise the parentheses cast y to the inferred type.
        if (inquiry && is("(") && !routine && e.type->kind != Kind::Proc && !e.is_type) return e;
        if (take("(")) {
            auto args = expr::arguments(*this, ")", &e);
            if (e.is_type) {
                if (args.size() != 1) fail("type cast expects one argument");
                if (args[0].prepared_call && (e.type->ordinal() || e.type->real()))
                    e = prepared_unary(std::move(args[0]), [&](Expr v) { return convert(std::move(v), e.type, true); });
                else e = convert(std::move(args[0]), e.type, true);
                e.invoked = false;
            } else e = call(std::move(e), std::move(args));
            continue;
        }
        if (routine) {
            if (e.sym->routine && (address || (expected && expected->kind == Kind::Proc))) {
                e.address = true;
                // Keep the routine symbol until the enclosing overload is
                // selected. Its first candidate need not have the right signature.
                e.untyped_address = address;
                c.reference(e.sym->routine);
                e.code = "((void*)&" + e.sym->routine->cpp + ")";
                e.type = b.ptr;
                e.storage = e.sym;
                return e;
            }
            e = call(std::move(e), {});
            continue;
        }
        if (take(".")) {
            At field_name = ident();
            e = field(std::move(e), field_name);
            e.origin = field_name;
            continue;
        }
        if (take("^")) {
            if (e.type->kind != Kind::Pointer) fail("cannot dereference a non-pointer");
            Type* t = e.type->base;
            Expr ref(t, t == b.untyped ? "(*(unsigned char*)(" + e.code + "))" : "(*(" + e.code + "))", true);
            ref.effect = e.effect;
            ref.demand = {u16(e.demand.score | 0x40), t->extended};
            e = std::move(ref);
            continue;
        }
        if (is("[")) {
            Type* t = e.type;
            while (t && t->kind == Kind::Class && !t->default_prop) t = t->base;
            if (t && t->default_prop) {
                e = expr::member(*this, e, t->default_prop, pos);
                continue;
            }
            ++pos;
            do {
                Expr index = expression();
                e = expr::indexed(*this, std::move(e), std::move(index));
            } while (take(","));
            expect("]");
            continue;
        }
        if (address) {
            if (!e.lvalue) fail("expected addressable expression");
            if (e.type->kind == Kind::Proc && pos->mode.delphi) {
                // In Delphi @ProcVar reads the code pointer, including nil.
                Expr ref(b.ptr, "((void*)(" + e.code + ")" + (e.type->of_object ? ".code)" : ")"));
                ref.effect = e.effect;
                ref.demand = e.demand;
                ref.untyped_address = true;
                return ref;
            }
            // Pascal const restricts the parameter, not the pointer type
            // produced by @. Keep that distinction across the ABI boundary.
            Type* ptr = c.pointer(e.type);
            Expr ref(ptr, "((" + ptr->cpp + ")&(" + (e.readonly ? e.code : e.target()) + "))");
            ref.storage = e.storage;
            ref.untyped_address = !pos->mode.typed_address;
            ref.effect = e.effect;
            ref.demand.score = e.demand.score;
            return ref;
        }
        return e;
    }
}

Expr Parser::expression(int min_precedence, Type* expected) {
    At start = pos;
    Expr e = primary(expected);
    if (!e.origin) e.origin = start;
    // An address of a routine has already been resolved, including the
    // receiver of a bound method. Don't implicitly call it again.
    if (!e.address) e = postfix(std::move(e), expected);
    while (!done() && expr::precedence(pos) >= min_precedence) {
        At op = next();
        Expr rhs = expression(expr::precedence(op) + 1);
        if (e.prepared_call && rhs.constant && (op->text() == "shl" || op->text() == "shr"))
            e = prepared_unary(std::move(e), [&](Expr v) { return binary(op, std::move(v), rhs); });
        else e = binary(op, std::move(e), std::move(rhs));
    }
    if (!e.origin) e.origin = start;
    return e;
}

String Parser::assignment(Expr dest, Expr value) {
    At target = dest.origin ? dest.origin : pos;
    if (dest.readonly) error(*target, "cannot modify a read-only value");
    if (dest.sym && dest.sym->role == Role::Property && dest.sym->writer.empty())
        error(*target, "property is read-only", dest.sym->at, "property declared here");
    if (dest.sym && dest.sym->role == Role::Property)
        return expr::property(*this, dest, dest.sym->writer, true, &value).code + ";";
    if (!dest.writable()) error(*target, "expected writable assignment target");
    bool prepare = pos->mode.delphi_order && dest.effect && !value.demand.constant &&
        (dest.type->real() ? dest.demand.score >= 0x1c03 :
         (dest.type->ordinal() || dest.type->pointer()) && left_first(":=", dest.demand, value.demand));
    String rhs = convert(std::move(value), dest.type).code;
    if (prepare) {
        String addr = fresh();
        return "{auto* " + addr + "=&(" + dest.target() + ");*" + addr + "=" + rhs + ";}";
    }
    return dest.target() + " = " + rhs + ";";
}

} // namespace Ftl::Pascal
