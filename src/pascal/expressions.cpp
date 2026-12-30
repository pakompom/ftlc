// MIT License, see LICENSE
#include "pascal/variants.h"

namespace Ftl::Pascal {

CaseLabels::CaseLabels(Parser& parser) : p(parser), value(p.fresh()) {
    At at = p.pos;
    selector = p.expression();
    bool delphi = at->mode.delphi;
    if (selector.type == p.b.variant) selector = p.convert(std::move(selector), p.b.i64);
    Type* t = selector.type;
    if (!t || selector.is_type || !(t->ordinal() || (!delphi && t->str())))
        error(*at, delphi ? "case selector must be an ordinal value" : "case selector must be an ordinal or string value");
    if (t->kind == Kind::ShortString) selector = p.convert(selector, p.b.str);
    if (t->wide_bool()) selector = p.convert(selector, p.b.boolean);
    p.expect("of");
    if (finished() || p.is(";")) p.fail("expected case label");
}

String CaseLabels::capture(const String& value, const Expr& selector) {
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

Vec<Expr> CaseLabels::patterns(bool* matches) {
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
    Vec<Expr> patterns;
    do {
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
        patterns.push_back(std::move(lo));
        patterns.push_back(range ? std::move(hi) : Expr{});
    } while (p.take(","));
    p.expect(":");
    return patterns;
}

String CaseLabels::test(const String& value, const Vec<Expr>& patterns) {
    String condition;
    for (usize i = 0; i < patterns.size(); i += 2) {
        const auto& lo = patterns[i];
        const auto& hi = patterns[i + 1];
        if (i) condition += "||";
        if (hi.type) condition += "(" + value + ">=(" + lo.code + ")&&" + value + "<=(" + hi.code + "))";
        else condition += "(" + value + "==(" + lo.code + "))";
    }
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
    if (op == "**") return 4;
    return -1;
}

static void capture_storage(Routine* proc, Symbol* s, At at) {
    // An absolute alias has no cell. Its expression names the original
    // storage, possibly through a chain of record or array aliases.
    while (s && s->absolute) s = s->absolute_target;
    if (!s || !s->frame()) return;
    for (auto* r = proc; r != s->frame(); r = r->parent) {
        if (!r->parent) error(*at, "variable belongs to an unrelated routine");
        auto& captures = r->parent->captures;
        if (!contains(captures, s)) captures.push_back(s);
        if (!contains(r->outer, s)) r->outer.push_back(s);
    }
}

// A class or class reference type can also stand for its metaclass value.
static String type_code(const Type* t) {
    const Type* cls = t->kind == Kind::ClassRef ? t->base : t;
    return cls->kind == Kind::Class ? cls->class_table() : t->cpp;
}

static Expr symbol(Parser& p, Symbol* s, At at) {
    if (s->role == Role::Type) s = s->type_variant(p.is("<"));
    if (s->deprecated && s->type->kind != Kind::Generic) s->warn_deprecated(at);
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
    if (p.proc && p.proc->nested && (s->role == Role::Var || s->role == Role::Result || s->typed_const))
        capture_storage(p.proc, s, at);
    if (s->routine && s->routine->nested) e.origin = at;
    e.sym = s;
    e.is_type = s->role == Role::Type;
    e.lvalue = s->role == Role::Var || s->role == Role::Const || s->role == Role::Result;
    e.readonly = s->readonly;
    if (e.lvalue) {
        e.storage = s;
        e.accessor_cost = 1;
        e.accessor_projection = !s->frame();
    }
    if (p.uses_in_statement && (s->role == Role::Var || s->role == Role::Result) &&
        s->frame() && s->frame() == p.proc) {
        p.uses_in_statement->push_back({s, at, Access::Read});
        e.use = p.uses_in_statement->size();
    }
    if (e.is_type) e.code = type_code(e.type);
    if (e.lvalue && !e.type->real()) e.demand.score = 0x40;
    e.demand.extended = e.type->extended;
    return e;
}

static Expr member(Parser& p, Expr base, Symbol* sym, At at, Type* accessor = nullptr) {
    p.scope->require_access(sym, at, accessor, base.type);
    base = p.hold(std::move(base));
    if (sym->composed) {
        // Composition exposes members with the visibility of "contains".
        // Its backing field can independently be strict private.
        Expr child = member(p, std::move(base), sym->composed, at, sym->scope->owner);
        return member(p, std::move(child), sym->composed->type->member(sym->name), at);
    }
    if (sym->role == Role::Type || sym->role == Role::Const || sym->role == Role::Var) return symbol(p, sym, at);
    Type* owner = base.type;
    if (base.is_type && owner->kind == Kind::Class) owner = p.c.meta(owner);
    Expr e = symbol(p, sym, at);
    e.receiver = base.code;
    if (owner->kind == Kind::Record && sym->role != Role::Field && (!base.lvalue || base.borrow))
        e.receiver_value = std::make_shared<Expr>(base);
    e.owner = owner;
    e.type_receiver = base.is_type;
    if (owner->kind == Kind::Record) e.storage = base.storage;
    e.effect = base.effect;
    e.demand = base.demand;
    if (owner->kind == Kind::Record && base.readonly) e.readonly = true;
    if (base.is_type || owner->kind == Kind::ClassRef) {
        if (sym->role == Role::Field) error(*at, "instance field requires an object");
        if (sym->role == Role::Property && !sym->class_member) error(*at, "instance property requires an object");
    }
    if (sym->role == Role::Field) {
        bool retained = owner->kind == Kind::Record && (!base.lvalue || base.borrow);
        Expr source;
        String name;
        if (retained) {
            source = base;
            base.code = name = p.fresh("view");
        }
        e.code = "(" + base.code + ")" + (owner->kind == Kind::Record ? "." : "->") + sym->cpp;
        e.lvalue = owner->kind != Kind::Record || base.lvalue;
        e.demand.score |= 0x40;
        e.demand.extended = e.type->extended;
        if (retained) e = p.project(std::move(e), {std::move(source)}, {name});
        e.accessor_cost = min(255u, base.scalar_cost() + 1);
        e.accessor_projection = true;
    }
    return e;
}

static Expr property(Parser& p, Expr e, const Symbol::Accessor& accessor, bool write, Expr* value = nullptr) {
    if (accessor.empty()) p.fail(write ? "property is read-only" : "property is write-only");
    At at = e.origin ? e.origin : p.pos;
    if (e.items.size() != e.sym->indices.size()) error(*at, "wrong number of property indices");
    // Accessors belong to the declaration. A new field or nonvirtual
    // method on a descendant cannot redirect an inherited property.
    Type* declaring = accessor.owner;
    Expr dest = e.receiver_value ? *e.receiver_value : Expr(declaring, e.receiver, true);
    dest.type = declaring;
    dest.readonly = e.readonly;
    dest.storage = e.storage;
    dest.demand = e.demand;
    dest.effect = e.effect;
    for (Symbol* field : accessor.path) dest = member(p, std::move(dest), field, at, declaring);
    dest.origin = at;
    if (dest.sym && dest.sym->role == Role::Routine) {
        dest.bound_routine = true;
        // Fixed selectors follow any explicit indices and precede the
        // setter value. Field-backed accessors take no implicit argument.
        if (e.sym->fixed_index) e.items.push_back(*e.sym->fixed_index);
        if (value) e.items.push_back(*value);
        return p.call(std::move(dest), std::move(e.items));
    }
    if (!e.items.empty()) p.fail("expected an indexed property accessor");
    if (value) return Expr(p.b.nothing, "(" + dest.target() + "=" + p.convert(*value, dest.type).code + ")");
    return dest;
}

// A field, pointee or element selected from a type in an inquiry has
// neither a storage location nor a runtime expression.
static Expr selected_type(Type* t) {
    Expr selected(t, {});
    selected.is_type = true;
    return selected;
}

static Expr dereference(Parser& p, const Expr& e) {
    Type* t = e.type->base;
    if (e.is_type) return selected_type(t);
    Expr ref(t, t == p.b.untyped ? "(*(unsigned char*)(" + e.code + "))" : "(*(" + e.code + "))", true);
    if (e.borrow && e.borrow->access == Projection::Access::Expression) {
        String name = p.fresh("view");
        ref.code = "(*(" + name + "))";
        ref = p.project(std::move(ref), {e}, {name});
    } else if (!e.lvalue) ref.borrow = e.borrow;
    ref.effect = e.effect;
    ref.accessor_cost = min(255u, e.scalar_cost() + 1);
    ref.accessor_projection = true;
    ref.demand = {u16(e.demand.score | 0x40), t->extended};
    return ref;
}

static Expr indexed(Parser& p, Expr e, Expr index, At at) {
    Type* t = e.type;
    if (t->kind == Kind::Pointer) {
        if (t == p.b.ptr || e.untyped_address)
            error(*at, "cannot index an untyped pointer");
        // With AUTODEREF, p[i] indexes p^ itself. Otherwise it indexes
        // successive pointed-to values, which may each be an entire array.
        if (at->mode.auto_deref && t->base->array()) {
            e = dereference(p, e);
            t = e.type;
        } else if (!at->mode.pointer_math && !t->pointer_math && t->base->kind != Kind::Char)
            error(*at, "indexing '" + display_type(t) + "' requires {$POINTERMATH ON}");
    }
    if (index.type == p.b.variant && !index.is_type) index = p.convert(std::move(index), t->index ? t->index : p.b.i64);
    if (index.is_type || !index.type->ordinal()) p.fail("expected an ordinal index");
    if (t->index ? !compatible_ordinal(index.type, t->index) : index.type->kind != Kind::Int)
        p.fail("incompatible index type");
    if (!t->array() && !t->str() && t->kind != Kind::Pointer) error(*at, "value is not indexable");
    Type* elem = t->str() ? (t->wide ? p.b.wch : p.b.ch) : t->base;
    if (e.is_type) return selected_type(elem);
    if (p.pos->mode.range_check && index.constant && (t->kind == Kind::Array || t->kind == Kind::ShortString)) {
        i64 low = t->kind == Kind::Array ? t->low : 0;
        if (index.value < low || index.value > t->high)
            error(*(index.origin ? index.origin : at), "index is outside " + std::to_string(low) + ".." + std::to_string(t->high));
    }
    if (index.type->wide_bool()) index = p.convert(std::move(index), p.b.boolean);
    if (index.type->kind == Kind::Char && index.type->bytes == 1)
        index = p.convert(std::move(index), p.b.u8, true);
    bool fixed = t->kind == Kind::Array && e.sym && e.sym->role == Role::Var;
    bool borrowed = e.borrow && e.borrow->access != Projection::Access::Expression &&
        !e.lvalue && t->kind == Kind::Pointer;
    bool retained = !borrowed && (e.borrow || (!e.lvalue && (t->array() || t->str())));
    bool index_first = false;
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
        if (!fixed && (e.effect || index.effect) &&
            !left_first("[]", e.demand, index.demand)) {
            index_first = true;
            if (!borrowed && !retained) {
                String temp = p.fresh();
                before = "(*({auto " + temp + "=(" + index.code + ");&(";
                index.code = temp;
            }
        }
    }
    Expr source, selector;
    String base_name, index_name;
    if (retained) {
        source = e;
        selector = index;
        e.code = base_name = p.fresh("view");
        index.code = index_name = p.fresh("index");
        selector.lvalue = false;
    }
    String sub = index.code;
    if (t->kind == Kind::Array && t->low != 0) sub = "((int64_t)(" + sub + ")-(" + std::to_string(t->low) + "))";
    if (t->str()) sub = "((int64_t)(" + sub + ")-1)";
    String root = "(" + e.code + ")";
    bool indirect = t->kind == Kind::Pointer || t->kind == Kind::Dynamic;
    Expr r(elem, root + "[" + sub + "]", e.lvalue || indirect);
    if (borrowed) {
        r.borrow = e.borrow->offset(t, sub, false, index_first);
        if (index_first) r.code = "(*(" + elem->cpp + "*)" + r.borrow->project(p, t) + ")";
    }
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
    if (elem->ordinal() || elem->pointer() || elem->real()) {
        r.accessor_cost = min(255u, e.scalar_cost() + index.scalar_cost() + 1);
        r.accessor_projection = true;
    }
    if (fixed) r.demand.score = index.demand.score | 0x40;
    else r.demand = binary_demand("[]", e.demand, index.demand);
    r.demand.extended = elem->extended;
    if (t->str() && r.write.empty()) r.write = root + ".write(" + sub + ")";
    if (!before.empty()) {
        r.code = before + r.code + ");}))";
        if (!r.write.empty()) r.write = before + r.write + ");}))";
    }
    if (retained) {
        if (index_first) return p.project(std::move(r), {std::move(selector), std::move(source)}, {index_name, base_name});
        return p.project(std::move(r), {std::move(source), std::move(selector)}, {base_name, index_name});
    }
    return r;
}

static Vec<Expr> arguments(Parser& p, StringView close, Expr* callee = nullptr) {
    Vec<Expr> args;
    if (p.take(close)) return args;
    do {
        // New(P, Init(...)) and Dispose(P, Done) name a method of P^.
        if (args.size() == 1 && callee && callee->sym && callee->sym->role == Role::Intrinsic &&
            (callee->sym->name == "new" || callee->sym->name == "dispose") &&
            args[0].type->kind == Kind::Pointer && args[0].type->base->object_type) {
            Expr object(args[0].type, p.fresh("object"));
            Expr place = dereference(p, object);
            Expr method = p.postfix(p.field(std::move(place), p.ident()));
            if (!method.invoked) p.fail("expected a constructor or destructor call");
            method.receiver = object.code;
            method.type = p.b.boolean; // whether construction succeeded, never a plain procedure
            args.push_back(std::move(method));
            continue;
        }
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
                Overloads choices(*callee);
                choices.next();
                while (auto* next = choices.next()) {
                    if (!p.scope->accessible(next, callee->owner)) continue;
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
        // Type inquiries and disabled assertions bind and typecheck the
        // argument, but do not evaluate even its innermost calls or reads.
        auto* uses = p.uses_in_statement;
        bool type_query = intrinsic && (sym->name == "sizeof" || sym->name == "bitsizeof" || sym->name == "typeinfo" || sym->name == "low");
        bool bound = intrinsic && (sym->name == "high" || sym->name == "length");
        if (type_query || (intrinsic && sym->name == "assert" && !p.pos->mode.assertions)) p.uses_in_statement = nullptr;
        usize before = uses ? uses->size() : 0;
        Expr a = p.expression(0, hint, type_query || bound ? Designator::TypeQuery : Designator::Value);
        p.uses_in_statement = uses;
        if (bound && uses) {
            // Some queries depend on the type alone, even if the argument
            // contains a call, an array index or a dereference.
            Kind k = a.type->kind;
            if (k == Kind::Array || (sym->name == "high" ?
                    a.type->ordinal() || k == Kind::Set || k == Kind::ShortString : k == Kind::Char)) {
                uses->resize(before);
                a.use = 0;
            }
        }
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
    if (a == p.b.variant || b == p.b.variant) return p.b.variant;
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
        if (selector.type == p.b.variant) selector = p.convert(std::move(selector), p.b.boolean);
        if (selector.type->kind != Kind::Bool || selector.is_type) error(*at, "expected a Boolean condition");
        if (selector.constant) selected = selector.value ? 0 : 1;
        p.expect("then");
        branch(selector.code);
        p.expect("else");
        branch({});
    } else {
        p.expect("case");
        CaseLabels labels(p);
        body = CaseLabels::capture(labels.value, labels.selector);
        while (!labels.finished()) {
            bool matches = false;
            branch(CaseLabels::test(labels.value, labels.patterns(&matches)));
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

Symbol* Parser::find_generic(At name, Type* receiver) const {
    if (!c.generic_routines) return nullptr;
    String key = generic_name(name->text());
    return receiver ? scope->visible_member(receiver, key) : scope->lookup(key, binding_limit);
}

// Bind "Name<...>", or leave the arguments to be deduced from the call.
Expr Parser::generic_member(const Expr* base, Symbol* found, At at) {
    Expr e;
    if (is("<")) e = specialized_routine(found, at);
    else {
        if (!at->mode.implicit_generics) error(*at, "generic routine requires specialize", found->at, "generic declared here");
        e.type = b.nothing;
        e.generic = found;
        e.origin = at;
    }
    Expr self;
    if (!base && found->scope->owner) {
        Scope* frame = scope;
        while (frame && !frame->owner) frame = frame->parent;
        if (!frame) error(*at, "member requires an object");
        self = frame->local("self") ? expr::symbol(*this, frame->local("self"), at) : expr::selected_type(frame->owner);
        base = &self;
    }
    if (base) {
        e.receiver = base->code;
        e.type_receiver = base->is_type;
        e.owner = base->is_type && base->type->kind == Kind::Class ? c.meta(base->type) : base->type;
        e.effect = base->effect;
        if (e.owner->kind == Kind::Record && (!base->lvalue || base->borrow))
            e.receiver_value = std::make_shared<Expr>(*base);
    }
    return e;
}

Expr Parser::lookup(At at) {
    const String& name = at->text();
    if (c.generic_routines && !is(".")) {
        auto* found = find_generic(at);
        // A plain routine of the same name wins, unless it is only the one
        // that System declares for everybody.
        auto deducible = [&] {
            if (!at->mode.implicit_generics || !is("(")) return false;
            auto* plain = scope->lookup(name, binding_limit);
            return !plain || (plain->scope == &c.system && found->scope != &c.system);
        };
        if (found && (generic_arity(true) || deducible())) return generic_member(nullptr, found, at);
    }
    // A handler nested inside a with can introduce a nearer binding.
    // Conversely, fields added by a nested with hide the handler variable
    // and may also hide a unit qualifier.
    Scope* layer = scope;
    for (usize i = withs.size(); i; --i) {
        const auto& receiver = withs[i - 1];
        while (layer && layer != receiver.scope) {
            if (auto* s = layer->local(name, binding_limit)) return expr::symbol(*this, s, at);
            layer = layer->parent;
        }
        const Expr& v = receiver.value;
        if (auto* s = scope->member(v.type, name, binding_limit)) return expr::member(*this, v, s, at);
    }
    Scope* where = scope;
    bool qualified = false;
    if (is(".") && (name == "system" || c.units.contains(name) || peek(2) == ".") && !scope->lookup(name, binding_limit)) {
        if (Scope* unit = unit_qualifier(at)) {
            where = unit;
            at = ident();
            qualified = true;
        }
    }
    const String& id = at->text();
    if (!qualified) {
        // A function's own name on the left hand side is its result cell.
        if (!is("(")) {
            for (auto* s = scope; s && s->routine; s = s->parent) {
                if (s->routine->scope == s && s->routine->name == id && s->local("result"))
                    return expr::symbol(*this, s->local("result"), at);
                if (s->local(id, binding_limit)) break;
            }
        }
    }
    Vec<Symbol*> candidates;
    Symbol* sym = where->lookup(id, binding_limit, &candidates, qualified);
    if (!sym && (!qualified || where == &c.system) && is_intrinsic(id))
        sym = c.define(&c.system, nullptr, Role::Intrinsic, b.nothing, id);
    if (!sym) {
        // The receiver of a with statement can have a type that depends on
        // a parameter, and provide the name.
        Independent report(c, withs.empty());
        where->unknown(at, nullptr, qualified, binding_limit);
    }
    if (sym->scope->owner && (sym->role == Role::Field || sym->role == Role::Property || sym->role == Role::Routine)) {
        Scope* frame = scope;
        while (frame && !frame->owner) frame = frame->parent;
        if (!frame) error(*at, "member requires an object");
        Expr self = frame->local("self") ? expr::symbol(*this, frame->local("self"), at) : Expr(frame->owner, frame->owner->tag);
        return expr::member(*this, self, sym, at);
    }
    if (sym->role == Role::Type) sym = where->type(id, generic_arity(true), binding_limit, qualified);
    Expr e = expr::symbol(*this, sym, at);
    if (candidates.size() > 1) {
        c.overload_sets.emplace_back(new Vec<Symbol*>(std::move(candidates)));
        e.candidates = c.overload_sets.back().get();
    }
    // A direct floating load occupies no address register. Reaching an
    // enclosing frame or a by-reference argument does.
    if (e.lvalue && e.type->real() && sym->frame()) {
        if (sym->frame() != proc) e.demand.score |= 0x40;
        else for (const Param& p : proc->params)
            if (p.name == id && (p.pass == Pass::Var || p.pass == Pass::Out || p.pass == Pass::ConstRef))
                e.demand.score |= 0x40;
    }
    return e;
}

Expr Parser::field(Expr base, At name, bool type_query) {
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
    if (base.is_type && base.type->kind == Kind::Dynamic && name->text() == "create") {
        Expr elements(b.set, {});
        elements.array_constructor = true;
        elements.origin = name;
        if (take("(") && !take(")")) {
            do {
                elements.items.push_back(expression(0, base.type->base));
                elements.effect |= elements.items.back().effect;
            } while (take(","));
            expect(")");
        }
        return convert(std::move(elements), base.type);
    }
    if (base.type->kind == Kind::Pointer && name->mode.auto_deref && !base.untyped_address)
        base = expr::dereference(*this, base);
    if (c.generic_routines) {
        auto* found = find_generic(name, base.type);
        if (found && (generic_arity(true) || (name->mode.implicit_generics && is("(") && !scope->member(base.type, name->text(), binding_limit))))
            return generic_member(&base, found, name);
    }
    Symbol* sym = scope->member(base.type, name->text(), binding_limit);
    if (!sym && base.type == b.variant) error(*name, "calling a method of a Variant needs OLE automation, which this target does not have");
    if (!sym) scope->unknown(name, base.type, false, binding_limit);
    if (type_query && base.is_type && sym->role == Role::Field) {
        scope->require_access(sym, name, nullptr, base.type);
        return expr::selected_type(sym->type);
    }
    return expr::member(*this, std::move(base), sym, name);
}

i64 Parser::ordinal() {
    At at = pos;
    Expr e = expression();
    if (!e.constant || !e.type->ordinal()) error(*at, "expected an ordinal constant");
    return e.value;
}

Expr Parser::primary(Type* expected) {
    At at = pos;
    if (!at->mode.delphi && is("specialize")) {
        next();
        At id = ident();
        if (auto* found = find_generic(id); found && is("<")) return generic_member(nullptr, found, id);
        Expr name = lookup(id);
        while (name.is_type && name.type->kind != Kind::Generic && take(".")) name = field(name, ident());
        if (!name.is_type) error(*id, "expected a generic type");
        Type* t = specialization(name.type, id, true);
        Expr e(t, expr::type_code(t));
        e.is_type = true;
        return e;
    }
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
        bool helper = frame->owner->kind == Kind::Helper;
        // The extended type takes precedence over a parent helper.
        Symbol* s = helper ? scope->visible_member(owner, id) : scope->member(owner, id, binding_limit);
        if (!s && helper && frame->owner->parent_helper) s = scope->visible_member(frame->owner->parent_helper, id);
        if (!s) error(*at, "unknown inherited method '" + id + "'");
        if (s->role == Role::Field) error(*at, "inherited requires a method or property");
        Expr e = expr::member(*this, expr::symbol(*this, frame->local("self"), at), s, at);
        // A helper extends the class itself, so its inherited call is an
        // ordinary one and still reaches an override in the instance.
        e.inherited = !helper || (s->routine && s->routine->owner->kind == Kind::Helper);
        if (named) return e;
        Vec<Expr> args;
        for (auto& param : current->params) args.push_back(expr::symbol(*this, frame->local(param.name), at));
        return call(e, std::move(args));
    }
    if (take("true")) return ordinal_value(b.boolean, 1);
    if (take("false")) return ordinal_value(b.boolean, 0);
    if (take("nil")) {
        Expr e(b.nil, "nullptr");
        e.numeric_address = true;
        return e;
    }
    if (at->mode.anonymous && (is("procedure") || is("function"))) return anonymous(next());
    if (at->kind == TK::Integer) {
        ++pos;
        u64 n = std::strtoull(at->text().c_str(), nullptr, 10);
        return c.integer_literal(at, at->text()[0] == '-' ? __int128(i64(n)) : __int128(n));
    }
    if (at->kind == TK::Real) {
        ++pos;
        auto v = real_literal(at->text());
        if (v.top_exponent()) error(*at, "real literal out of range");
        Expr e(real_constant_type(v), real_code(v));
        e.real = v;
        e.literal = true;
        e.demand = {0, true, true};
        return e;
    }
    if (at->kind == TK::Text) {
        ++pos;
        {
        const String& s = at->text();
        if (s.size() != 1) return c.text(s);
        Expr e = ordinal_value(b.ch, u8(s[0]));
        e.text = s;
        return e;
    }
    }
    if (at->kind == TK::Id) return lookup(next());
    fail("expected expression");
}

// An anonymous routine is bound where it appears, like a nested routine
// that has exactly one use. The enclosing storage it needs moves into a
// counted box, so the resulting closure can outlive the enclosing call.
Expr Parser::anonymous(At keyword) {
    if (!withs.empty()) error(*keyword, "an anonymous routine inside a with statement is unsupported");
    bool function = keyword->text() == "function";
    Routine* r = c.routine(keyword);
    r->anonymous = r->nested = true;
    r->parent = proc;
    r->name = r->cpp = c.names ? c.names->prefix + "a" + std::to_string(++c.names->routines) : fresh("ps_anon");
    if (take("(")) r->params = parameters();
    r->result = b.nothing;
    if (function) {
        if (pos->kind == TK::Id && peek(1) == ":") r->operator_result = ident()->text();
        expect(":");
        r->result = signature_type(*this);
    }
    while (pos->kind == TK::Id && (is("cdecl") || is("stdcall") || is("register"))) r->convention = routine_convention(*this);
    {
        // Its names belong to this point of the enclosing body, before any
        // global that is declared later.
        struct Order {
            Compiler& c;
            u32 order;
            bool frozen;
            ~Order() { c.declaration_order = order; c.frozen_order = frozen; }
        } restore{c, c.declaration_order, c.frozen_order};
        if (binding_limit != UINT32_MAX) {
            c.declaration_order = binding_limit;
            c.frozen_order = true;
        }
        c.open_routine(scope, r);
        Parser body(c, r->scope, pos, end);
        body.binding_limit = binding_limit;
        body.declarations();
        r->binding_limit = binding_limit == UINT32_MAX ? c.binding_limit() : binding_limit;
        r->body = body.capture_body();
        pos = body.pos;
    }
    Expr e(c.type(Kind::Proc, keyword), {});
    e.type->params = r->params;
    e.type->result = r->result;
    e.type->reference = true;
    e.type->bytes = 8;
    e.type->managed = true;
    e.type->convention = r->convention;
    c.use_type(e.type);
    e.origin = keyword;
    e.effect = true;
    e.closure = r;
    e.code = c.closure(r, e.type, false);
    return e;
}

Expr Parser::postfix(Expr e, Type* expected, Designator context) {
    bool type_query = context == Designator::TypeQuery;
    bool address = e.address;
    e.address = false;
    for (;;) {
        if (e.is_type && (e.type->kind == Kind::Generic || (e.type->instance && e.type->instance->self == e.sym && is("<")))) {
            e.type = specialization(e.type, e.origin ? e.origin : pos);
            e.code = expr::type_code(e.type);
            e.sym = nullptr;
        }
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
        if (context == Designator::TypeOf && is("(") && !routine && e.type->kind != Kind::Proc && !e.is_type) return e;
        if (type_query && e.is_type && e.code.empty() && is("(")) fail("expected a type name for cast");
        if (take("(")) {
            auto args = expr::arguments(*this, ")", e.generic ? nullptr : &e);
            if (e.generic) {
                auto bound = deduced_routine(e.generic, args, e.origin);
                if (!bound) error(*e.origin, "cannot deduce the generic arguments of '" + e.origin->spelling() + "'",
                                  e.generic->at, "generic declared here");
                e.sym = bound->sym;
                e.type = bound->type;
                e.code = bound->code;
                e.candidates = bound->candidates;
                e.generic = nullptr;
            }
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
                // Only a nested procedural type can hold the frame as well.
                bool framed = e.sym->routine->nested && !e.sym->routine->external;
                if (framed && !pos->mode.nested_procvars)
                    error(*(e.origin ? e.origin : pos), "cannot take the address of a nested routine");
                e.address = true;
                // Keep the routine symbol until the enclosing overload is
                // selected. Its first candidate need not have the right signature.
                e.untyped_address = address;
                if (!framed) c.reference(e.sym->routine);
                e.code = "((void*)&" + e.sym->routine->cpp + ")";
                e.type = b.ptr;
                e.storage = e.sym;
                return e;
            }
            e = call(std::move(e), {});
            continue;
        }
        if (take(".")) {
            if (!pos->mode.delphi && pos->kind == TK::Id && pos[1].kind == TK::Id) take("specialize");
            At field_name = ident();
            e = field(std::move(e), field_name, type_query);
            e.origin = field_name;
            continue;
        }
        // A type may be followed through a field, index or pointer in
        // SizeOf and similar queries. It never denotes runtime storage.
        if (!type_query && e.is_type && (is("^") || is("[")))
            error(*(e.origin ? e.origin : pos), "expected a variable, got a type");
        if (take("^")) {
            if (e.type->kind != Kind::Pointer) fail("cannot dereference a non-pointer");
            e = expr::dereference(*this, e);
            continue;
        }
        if (is("[")) {
            Type* t = e.type;
            Symbol* implicit = nullptr;
            if (t && t->members)
                for (; t && !implicit; t = t->ancestor()) {
                    implicit = t->default_prop;
                    for (auto* h = scope->helper(t, binding_limit); h; h = h->parent_helper)
                        if (h->default_prop) { implicit = h->default_prop; break; }
                }
            if (implicit) {
                // FPC permits the implicit [] accessor independently of
                // whether the property name is visible at this site.
                e = expr::member(*this, e, implicit, pos, implicit->scope->owner);
                continue;
            }
            At bracket = next();
            if (t == b.variant && !e.is_type) {
                Vec<Expr> indices;
                do indices.push_back(expression()); while (take(","));
                expect("]");
                e = variant::element(*this, std::move(e), std::move(indices), bracket);
                continue;
            }
            do {
                Expr index = expression();
                e = expr::indexed(*this, std::move(e), std::move(index), bracket);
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
            Type* ptr = c.pointer(e.type, pos->mode.pointer_math);
            access(e, Access::Address);
            Expr ref(ptr, "((" + ptr->cpp + ")&(" + (e.readonly ? e.code : e.target()) + "))");
            ref.storage = e.storage;
            ref.borrow = e.borrow;
            ref.untyped_address = !pos->mode.typed_address;
            ref.effect = e.effect;
            ref.demand.score = e.demand.score;
            if (e.borrow && e.borrow->access == Projection::Access::Expression) {
                String name = fresh("view");
                ref.code = "((" + ptr->cpp + ")&(" + name + "))";
                Expr source = e;
                if (!e.readonly) source.code = e.target();
                ref = project(std::move(ref), {std::move(source)}, {name});
            }
            return ref;
        }
        return e;
    }
}

String Compiler::read_property(Type* owner, const String& self, Symbol* prop, Type* as) {
    Parser p(*this, owner->members, prop->at, prop->at + 1);
    Expr e(prop->type, {});
    e.sym = prop;
    e.owner = owner;
    e.receiver = self;
    e.origin = prop->at;
    return p.convert(expr::property(p, std::move(e), prop->reader, false), as).code;
}

Expr Parser::expression(int min_precedence, Type* expected, Designator context) {
    At start = pos;
    Expr e = primary(expected);
    if (!e.origin) e.origin = start;
    // An address of a routine has already been resolved, including the
    // receiver of a bound method. Don't implicitly call it again.
    if (!e.address) e = postfix(std::move(e), expected, context);
    while (!done() && expr::precedence(pos) >= min_precedence) {
        At op = next();
        auto* uses = uses_in_statement;
        if (e.type == b.boolean && e.constant && !op->mode.bool_complete &&
            ((op->text() == "and" && !e.value) || (op->text() == "or" && e.value)))
            uses_in_statement = nullptr;
        Expr rhs = expression(expr::precedence(op) + 1);
        uses_in_statement = uses;
        if (e.prepared_call && rhs.constant && (op->text() == "shl" || op->text() == "shr"))
            e = prepared_unary(std::move(e), [&](Expr v) { return binary(op, std::move(v), rhs); });
        else e = binary(op, std::move(e), std::move(rhs));
    }
    if (!e.origin) e.origin = start;
    return e;
}

// Whether a call can produce its interface directly in this variable: one of
// the routine that the call itself does not use.
static bool receives(const Expr& dest, const Expr& value) {
    Symbol* s = dest.sym;
    Routine* r = s && dest.code == s->cpp ? s->frame() : nullptr;
    if (!r || value.code.find(s->cpp) != String::npos) return false;
    for (const Param& p : r->params)
        if (p.name == s->name) return p.pass == Pass::Value;
    return true;
}

Assignment Parser::assignment(Expr dest, Expr value) {
    At target = dest.origin ? dest.origin : pos;
    if (dest.readonly) error(*target, "cannot modify a read-only value");
    if (dest.sym && dest.sym->role == Role::Property && dest.sym->writer.empty())
        error(*target, "property is read-only", dest.sym->at, "property declared here");
    if (dest.sym && dest.sym->role == Role::Property) {
        auto setter = expr::property(*this, dest, dest.sym->writer, true, &value);
        return {Assignment::Setter, std::move(dest), std::move(setter)};
    }
    if (!dest.writable()) error(*target, "expected writable assignment target");
    if (dest.type->kind == Kind::Open)
        error(*target, "cannot assign to an open array parameter as a whole");
    bool prepare = pos->mode.delphi_order && dest.effect && !value.demand.constant &&
        (dest.type->real() ? dest.demand.score >= 0x1c03 :
         (dest.type->ordinal() || dest.type->pointer()) && left_first(":=", dest.demand, value.demand));
    if (dest.sym && dest.sym == value.sym && !dest.effect && !value.effect && dest.code == value.code)
        warn_at(Warn::SelfAssign, *target, "'" + dest.sym->at->spelling() + "' is assigned to itself");
    access(dest, Access::Write);
    Expr rhs = convert(std::move(value), dest.type);
    if (rhs.interface_result && !receives(dest, rhs)) rhs = hold(std::move(rhs));
    if (rhs.concat && !dest.effect && rhs.concat->parts[0].code == dest.code && dest.write.empty() && !dest.borrow) {
        // Appending can reuse the destination's own block.
        String append = "ps_assign_concat<" + String(dest.type->wide ? "char16_t" : "char") + ">(" + dest.code + "," + rhs.concat->list() + ")";
        rhs.code = sequenced(rhs.concat->prefix, append);
        return {Assignment::Setter, std::move(dest), std::move(rhs)};
    }
    String prefix;
    if (prepare && dest.borrow) {
        dest.code = capture(prefix, dest, dest.type, dest.target(), true);
        dest.write.clear();
        dest.borrow.reset();
    }
    return {prepare ? Assignment::AddressFirst : Assignment::ValueFirst,
            std::move(dest), std::move(rhs), std::move(prefix)};
}

} // namespace Ftl::Pascal
