// MIT License, see LICENSE
#include "pascal/variants.h"

namespace Ftl::Pascal {

const ExprDetails ExprRest::none;
ExprRest::ExprRest(const ExprRest& x) : details(x.details ? std::make_unique<ExprDetails>(*x.details) : nullptr) {}
ExprDetails& ExprRest::edit() {
    if (!details) details = std::make_unique<ExprDetails>();
    return *details;
}

Code Parser::keep(Code value, const Type* t, At at) {
    if (constant_context) error(*at, "expected a constant expression");
    if (!proc) return value;
    // C++ destroys locals in reverse order. Declare each operand after
    // the value that needs it so the operand lives longer.
    auto& held = proc->held;
    auto slot = held.end();
    while (slot != held.begin() && cpp::any_part(value, [&](Code part) { return cpp::is(part, slot[-1].name); })) --slot;
    Code name = fresh("held");
    auto declare = [&](String type) { held.insert(slot, {std::move(type), String(cpp::leaf(name))}); };
    if (t->kind == Kind::Interface && !t->raw_interface) {
        declare("PsHeld");
        return cpp::kept(cpp::call("ps_hold", {name, value}));
    }
    if (t->observable()) {
        declare("PsKept<" + t->cpp + ">");
        // In a loop, this releases the previous value first.
        return cpp::kept(cpp::acting(cpp::splice(Level::Primary, {name, ".fill(new(", name, ".clear())" + t->cpp + "(", value, "))"})));
    }
    declare(t->cpp);
    return cpp::kept(cpp::compute("ps_keep", {name, value}));
}

void Parser::keep(Expr& e, At at) {
    // A field-backed array property borrows the field even though Pascal
    // disallows assigning to it directly. A method result owns a handle.
    if (e.lvalue || e.kept || (e.property_field && e.type->kind == Kind::Dynamic)) return;
    e.code = keep(e.code, e.type, at);
    e.releases = false;
    e.kept = true;
}

void Parser::keep_receiver(Expr& callee, At at) {
    if (!callee.receiver_value || callee.kept) return;
    Code& self = callee.rest.edit().receiver;
    self = keep(self, callee.owner, at);
    callee.kept = true;
}

Expr Parser::hold(Expr e) {
    if (e.releases) keep(e, e.origin ? e.origin : pos);
    return e;
}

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

Code CaseLabels::capture(Code value, const Expr& selector) {
    Type* t = selector.type;
    bool narrow = t->kind == Kind::Char && !t->wide;
    return cpp::bind(Node::Copy, value, narrow ? cpp::cast("unsigned char", selector.code) : selector.code);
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
        if (t->ordinal() && e.constant) e.code = promoted_number(t, e.value);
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

Code CaseLabels::test(Code value, const Vec<Expr>& patterns) {
    Code condition = nullptr;
    for (usize i = 0; i < patterns.size(); i += 2) {
        const auto& lo = patterns[i];
        const auto& hi = patterns[i + 1];
        Code match = hi.type ? cpp::infix(cpp::infix(value, ">=", lo.code), "&&", cpp::infix(value, "<=", hi.code))
                             : cpp::infix(value, "==", lo.code);
        condition = condition ? cpp::infix(condition, "||", match) : match;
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
    // Resolve absolute aliases before capturing storage.
    while (s && s->absolute) s = s->absolute_target;
    if (!s || !s->frame()) return;
    if (proc != s->frame()) s->exposed = true;
    for (auto* r = proc; r != s->frame(); r = r->parent) {
        if (!r->parent) error(*at, "variable belongs to an unrelated routine");
        auto& captures = r->parent->captures;
        if (!contains(captures, s)) captures.push_back(s);
        if (!contains(r->outer, s)) r->outer.push_back(s);
    }
}

// In value context, class names denote metaclass values.
static Code type_code(const Type* t) {
    const Type* cls = t->kind == Kind::ClassRef ? t->base : t;
    return cls->kind == Kind::Class ? cls->class_table() : cpp::name(t->cpp);
}

static Expr symbol(Parser& p, Symbol* s, At at) {
    if (s->role == Role::Type) s = s->type_variant(p.is("<"));
    if (s->deprecated && s->type->kind != Kind::Generic) s->warn_deprecated(at);
    if (s->role == Role::Var) s->referenced = true;
    if (s->role == Role::Const && !s->typed_const) {
        Expr e = *s->value;
        e.origin = nullptr; // diagnose at this use, not the constant's initializer
        e.array_constructor = false; // a named set already has an element type
        e.readonly = true;
        e.invoked = false;
        return e;
    }
    Expr e = s->value ? *s->value : Expr(s->type, cpp::name(s));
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

// A field can hold an address into its record, including as a pointer-sized integer.
static bool holds_address(const Type* t) { return t->points() || (t->kind == Kind::Int && t->bytes == 8); }

static Expr member(Parser& p, Expr base, Symbol* sym, At at, Type* accessor = nullptr) {
    p.scope->require_access(sym, at, accessor, base.type);
    base = p.hold(std::move(base));
    if (sym->composed) {
        // Use the visibility of "contains" even if the backing field is strict private.
        Expr child = member(p, std::move(base), sym->composed, at, sym->scope->owner);
        return member(p, std::move(child), sym->composed->type->member(sym->name), at);
    }
    if (sym->role == Role::Type || sym->role == Role::Const || sym->role == Role::Var) return symbol(p, sym, at);
    Type* owner = base.type;
    if (base.is_type && owner->kind == Kind::Helper)
        error(*at, "select helper members through '" + display_type(owner->base) + "'");
    if (base.is_type && owner->kind == Kind::Class) owner = p.c.meta(owner);
    Expr e = symbol(p, sym, at);
    if (at->mode.multi_helpers && sym->routine && sym->routine->is_overload &&
        sym->scope->owner->kind == Kind::Helper && !accessor && sym->name == at->text()) {
        auto groups = p.scope->helper_overloads(e, p.binding_limit);
        if (groups.size() > 1) {
            p.c.overload_sets.emplace_back(new Vec<Symbol*>(std::move(groups)));
            e.candidates = p.c.overload_sets.back().get();
        }
    }
    if (sym->role != Role::Field || e.type->kind == Kind::Proc) {
        // A helper can modify Self through a writable cast or string element.
        e.rest.edit().receiver = base.lvalue && owner->by_address() ? base.target() : base.code;
    }
    e.receiver_value = owner->by_address() && !base.lvalue && !base.is_type && !base.is_constant();
    e.nil_receiver = base.numeric_address && !base.value;
    e.owner = owner;
    e.type_receiver = base.is_type;
    if (owner->kind == Kind::Record) e.storage = base.storage;
    e.demand = base.demand;
    if (owner->kind == Kind::Record && base.readonly) e.readonly = true;
    if (base.is_type || owner->kind == Kind::ClassRef) {
        if (sym->role == Role::Field) error(*at, "instance field requires an object");
        if (sym->role == Role::Property && !sym->property->class_member) error(*at, "instance property requires an object");
    }
    if (sym->role == Role::Field) {
        if (e.receiver_value && (owner->observable() || (owner->managed && holds_address(e.type))))
            p.keep(base, at);
        bool indirect = owner->kind != Kind::Record;
        e.code = cpp::field(indirect ? p.nonnull(base.code) : base.code, indirect, sym);
        e.lvalue = owner->kind != Kind::Record || base.lvalue;
        e.demand.score |= 0x40;
        e.demand.extended = e.type->extended;
        e.accessor_cost = min(255u, base.scalar_cost() + 1);
        e.accessor_projection = true;
    }
    e.kept = base.kept;
    return e;
}

static Expr property(Parser& p, Expr e, Expr* value = nullptr) {
    const auto& spec = *e.sym->property;
    const auto& accessor = value ? spec.writer : spec.reader;
    if (accessor.empty()) p.fail(value ? "property is read-only" : "property is write-only");
    At at = e.origin ? e.origin : p.pos;
    // Resolve inherited accessors in the declaring type to avoid shadowing.
    Type* declaring = accessor.owner;
    Expr dest(declaring, e.rest->receiver, !e.receiver_value);
    dest.is_type = spec.class_member && (e.type_receiver || (e.owner && e.owner->kind == Kind::ClassRef));
    dest.kept = e.kept;
    dest.readonly = e.readonly;
    dest.storage = e.storage;
    dest.demand = e.demand;
    for (Symbol* field : accessor.path) dest = member(p, std::move(dest), field, at, declaring);
    dest.origin = at;
    if (dest.sym && dest.sym->role == Role::Routine) {
        // Indexed properties select an accessor overload using the supplied indices.
        dest.bound_routine = spec.indices.empty();
        if (!dest.bound_routine) {
            dest.indexed_accessor = true;
            auto* group = declaring->members->visible_member(declaring, dest.sym->name);
            if (group && group->routine) dest.sym = group;
        }
        // Pass the fixed index after explicit indices and before the setter value.
        if (spec.fixed_index) e.rest.edit().items.push_back(*spec.fixed_index);
        if (value) e.rest.edit().items.push_back(*value);
        return p.call(std::move(dest), std::move(e.rest.edit().items));
    }
    if (!e.rest->items.empty()) p.fail("expected an indexed property accessor");
    if (value) return Expr(p.b.nothing, cpp::splice(Level::Assign, {cpp::at(dest.target(), Level::Unary), "=", p.convert(*value, dest.type).code}));
    return dest;
}

// Type queries can select fields or elements without evaluating a base expression.
static Expr selected_type(Type* t) {
    Expr selected(t, Code());
    selected.is_type = true;
    return selected;
}

static Expr dereference(Parser& p, const Expr& e) {
    Type* t = e.untyped_address ? p.b.untyped : e.type->base;
    if (e.is_type) return selected_type(t);
    Code ptr = t == p.b.untyped ? cpp::cast("unsigned char*", e.code) : e.code;
    Expr ref(t, cpp::deref(p.nonnull(ptr)), true);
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
        // AUTODEREF indexes p^ as an array. Otherwise p[i] uses pointer arithmetic.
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
    if (e.is_type) {
        Expr field = selected_type(elem);
        field.packed_bits = t->element_bits;
        return field;
    }
    if (p.pos->mode.range_check && index.constant && (t->kind == Kind::Array || t->kind == Kind::ShortString)) {
        i64 low = t->kind == Kind::Array ? t->low : 0;
        if (index.value < low || index.value > t->high)
            error(*(index.origin ? index.origin : at), "index is outside " + std::to_string(low) + ".." + std::to_string(t->high));
    }
    if (index.type->wide_bool()) index = p.convert(std::move(index), p.b.boolean);
    if (index.type->kind == Kind::Char && index.type->bytes == 1)
        index = p.convert(std::move(index), p.b.u8, true);
    bool fixed = t->kind == Kind::Array && e.sym && e.sym->role == Role::Var;
    e = p.hold(std::move(e));
    // Indexing a cast pointer borrows its buffer. Retaining it would
    // delay finalizers and force a copy on the next SetLength.
    bool borrowed = t->kind == Kind::Dynamic && e.code->op == Op::Make && (e.code->detail & Node::Pointer);
    if (borrowed) {
        e.type = p.c.pointer(elem);
        e.code = cpp::pointer_cast(elem, (*e.code)[0]);
    } else if (t->kind == Kind::Dynamic) {
        // An element address may outlive the array expression.
        p.keep(e, at);
    }
    Steps steps;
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
        // An index evaluated first may reassign the base. Defer the address calculation.
        if (!fixed && (e.acts() || index.acts()) &&
            !left_first("[]", e.demand, index.demand)) {
            index.code = p.operand(index);
            e.code = p.operand(e, SlotFlag::Accessed | (e.lvalue ? SlotFlag::Reference : 0));
            steps = {index.code, e.code};
        }
    }
    // Rebase the index. Widen it first unless promotion to int already does.
    i64 low = t->str() ? 1 : t->kind == Kind::Array ? t->low : 0;
    Code sub = index.code;
    if (index.constant)
        sub = promoted_number(p.b.i64, i64(u64(index.value) - u64(low)));
    else if (low) {
        u64 distance = low < 0 ? 0 - u64(low) : u64(low);
        Code offset = cpp::text(std::to_string(distance) + (distance > u64(INT64_MAX) ? "ULL" : ""), Level::Primary);
        sub = cpp::infix(index.type->bytes < 4 ? sub : cpp::cast("int64_t", sub), low < 0 ? "+" : "-", offset);
    }
    if (t->element_bits) {
        if (p.pos->mode.range_check)
            sub = cpp::checked("ps_checked_index", {index.code, std::to_string(t->low), std::to_string(t->high)});
        Expr r(elem, cpp::order(steps, cpp::index(e.code, sub, e.type)));
        r.packed_bits = t->element_bits;
        r.readonly = !e.writable();
        if (!r.readonly)
            r.code = cpp::place(r.code, cpp::order(steps, cpp::query(e.code, "write", {sub})));
        r.demand = binary_demand("[]", e.demand, index.demand);
        return r;
    }
    bool indirect = t->kind == Kind::Pointer || t->kind == Kind::Dynamic;
    // A reference to the element must not outlive its owner.
    bool literal = t->kind == Kind::String && e.code->op == Op::Literal;
    Expr r(elem, nullptr, e.lvalue || indirect || literal);
    const bool location = r.lvalue || e.kept;
    const bool writable_text = t->str() && location && !literal;
    if (p.pos->mode.range_check && t->kind != Kind::Pointer) {
        auto checked = [&](cpp::Fragment helper) {
            return cpp::checked(helper, {e.code, index.code, t->str() ? String("1") : std::to_string(t->low)});
        };
        r.code = cpp::stored(borrowed ? cpp::checked("ps_checked_dynamic_at", {e.code, index.code}) : checked("ps_checked_at"));
        if (!location) r.code = cpp::make(elem, {r.code});
        else if (writable_text) r.code = cpp::place(r.code, cpp::stored(checked("ps_checked_write")), true);
    } else {
        r.code = cpp::index(e.type->kind == Kind::Pointer ? p.nonnull(e.code) : e.code, sub, e.type);
        // Writing detaches a shared buffer.
        if (writable_text) r.code = cpp::place(r.code, cpp::stored(cpp::query(e.code, "write", {sub})), true);
    }
    if (location) r.code = cpp::stored(r.code);
    r.kept = e.kept;
    r.code = cpp::order(steps, r.code, location ? Node::Location : 0);
    if ((t->kind == Kind::Array || t->kind == Kind::ShortString) && index.constant) r.storage = e.storage;
    // A const dynamic array still allows element writes through its handle.
    r.readonly = literal || (e.readonly && !indirect);
    if (elem->ordinal() || elem->pointer() || elem->real()) {
        r.accessor_cost = min(255u, e.scalar_cost() + index.scalar_cost() + 1);
        r.accessor_projection = true;
    }
    if (fixed) r.demand.score = index.demand.score | 0x40;
    else r.demand = binary_demand("[]", e.demand, index.demand);
    r.demand.extended = elem->extended;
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
            method.rest.edit().receiver = object.code;
            method.type = p.b.boolean; // constructor success flag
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
            // Defer callback resolution until all arguments determine the overload.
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
        // Type-check unevaluated arguments without recording reads or writes.
        auto* uses = p.uses_in_statement;
        const auto* facts = intrinsic ? builtin_facts(sym->name) : nullptr;
        bool type_query = facts && facts->type_only, bound = facts && facts->extent;
        if (type_query || (intrinsic && sym->name == "assert" && !p.pos->mode.assertions)) p.uses_in_statement = nullptr;
        usize before = uses ? uses->size() : 0;
        Expr a = p.expression(0, hint, type_query || bound ? Designator::TypeQuery : Designator::Value);
        p.uses_in_statement = uses;
        if (bound && uses) {
            // Discard operand uses if the type determines the bound.
            Kind k = a.type->kind;
            if (k == Kind::Array || (sym->name == "high" ?
                    a.type->ordinal() || k == Kind::Set || k == Kind::ShortString : k == Kind::Char)) {
                uses->resize(before);
                a.use = 0;
            }
        }
        bool write = intrinsic && (sym->name == "write" || sym->name == "writeln" ||
                                   (sym->name == "writestr" && !args.empty()));
        if (write && a.type->kind == Kind::Proc && !a.is_type)
            a = p.call(std::move(a), {});
        if (p.is(":")) {
            if (!write && !(intrinsic && sym->name == "str" && args.empty()))
                p.fail("formatting is only allowed in Write, WriteLn, WriteStr and the first argument of Str");
            if (write && args.empty() && a.type->file())
                p.fail("a file argument cannot have a field width");
            // Untyped text constants use their UTF-16 length for a field width.
            if (write && a.literal && !a.typed_text && a.type->str() &&
                std::ranges::any_of(a.text, [](char c) { return u8(c) >= 128; }))
                a = p.convert(std::move(a), p.b.wide);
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
            a.rest.edit().format = std::move(format);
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
    struct Branch { Code test; Expr value; };
    Vec<Branch> branches;
    Type* result = nullptr;
    auto branch = [&](Code test) {
        At start = p.pos;
        Expr value = p.expression(0, expected);
        if (value.is_type || value.type == p.b.nothing) error(*start, "expected a value in conditional expression");
        result = choice_type(p, start, result, value.type);
        branches.push_back({test, std::move(value)});
    };
    Steps body;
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
        branch(nullptr);
    } else {
        p.expect("case");
        CaseLabels labels(p);
        body.push_back(CaseLabels::capture(labels.value, labels.selector));
        while (!labels.finished()) {
            bool matches = false;
            branch(CaseLabels::test(labels.value, labels.patterns(&matches)));
            if (matches) selected = branches.size() - 1;
            if (!labels.finished()) p.expect(";");
        }
        if (p.take("else") || p.take("otherwise")) {
            if (selected == ~usize(0) && (labels.selector.constant || labels.selector.literal))
                selected = branches.size();
            branch(nullptr);
            p.take(";");
        } else if (!labels.exhaustive()) p.fail("case expression is not exhaustive");
        p.expect("end");
        selector = std::move(labels.selector);
    }
    // Check all branches before folding, including unreachable ones.
    bool fold = p.constant_context && selected < branches.size();
    for (auto& arm : branches) {
        fold &= arm.value.is_constant();
        arm.value = p.convert(std::move(arm.value), result);
    }
    if (fold) return std::move(branches[selected].value);
    // Evaluate temporaries only in the selected branch.
    Expr e(result, Code());
    e.demand = {selector.demand.score, result->extended};
    for (usize i = 0; i < branches.size(); ++i) {
        auto& arm = branches[i];
        if (i + 1 < branches.size()) body.push_back(cpp::splice(Level::Loose, {"if(", arm.test, ")"}));
        e.demand.score |= arm.value.demand.score;
        body.push_back(cpp::splice(Level::Loose, {"return ", cpp::assigned(arm.value.code), ";"}));
    }
    e.code = cpp::splice(Level::Primary, {"[&]()->" + result->cpp + "{", cpp::splice(Level::Loose, body), "}()"});
    return e;
}

static Expr address(Parser& p, Type* expected) {
    Expr e = p.primary(expected);
    e.address = true;
    return p.postfix(std::move(e), expected);
}

} // namespace expr

Symbol* Parser::find_generic(At name, Type* receiver) const {
    String key = generic_name(name->text());
    return receiver ? scope->visible_member(receiver, key) : scope->lookup(key, binding_limit);
}

// Bind explicit generic arguments or defer deduction until the call.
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
    if (!base && found->scope->members()) {
        Scope* frame = scope;
        while (frame && !frame->owner) frame = frame->parent;
        if (!frame) error(*at, "member requires an object");
        self = frame->local("self") ? expr::symbol(*this, frame->local("self"), at) : expr::selected_type(frame->owner);
        base = &self;
    }
    if (base) {
        e.rest.edit().receiver = base->code;
        e.type_receiver = base->is_type;
        e.owner = base->is_type && base->type->kind == Kind::Class ? c.meta(base->type) : base->type;
        e.receiver_value = e.owner->by_address() && !base->lvalue && !base->is_type && !base->is_constant();
        e.kept = base->kept;
    }
    return e;
}

Expr Parser::lookup(At at, Designator context) {
    const String& name = at->text();
    if (at->word->folded->generic_routine && !is(".")) {
        auto* found = find_generic(at);
        // A local generic takes precedence over a non-generic System routine.
        auto deducible = [&] {
            if (!at->mode.implicit_generics || !is("(")) return false;
            auto* plain = scope->lookup(name, binding_limit);
            return !plain || (plain->scope == &c.system && found->scope != &c.system);
        };
        if (found && (generic_arity(true) || deducible())) return generic_member(nullptr, found, at);
    }
    // Search local scopes and with receivers in nesting order. Either can
    // shadow a handler variable or unit name.
    Scope* layer = scope;
    for (usize i = withs.size(); i; --i) {
        const auto& receiver = withs[i - 1];
        while (layer && layer != receiver.scope) {
            if (auto* s = layer->local(name, binding_limit)) return expr::symbol(*this, s, at);
            layer = layer->parent;
        }
        const Expr& v = receiver.value;
        if (auto* s = scope->member(v.type, at, binding_limit)) return expr::member(*this, v, s, at);
    }
    Scope* where = scope;
    bool qualified = false;
    if (Scope* unit = unit_qualifier(at)) {
        where = unit;
        at = ident();
        qualified = true;
    }
    const String& id = at->text();
    // A bare function name in a Delphi expression calls the function.
    // Assignment targets still refer to its result, including fields and elements.
    if (!qualified && (!at->mode.delphi || context == Designator::Target)) {
        if (!is("(")) {
            for (auto* s = scope; s && s->routine; s = s->parent) {
                if (s->routine->scope == s && s->routine->name == id && s->routine->result_var)
                    return expr::symbol(*this, s->routine->result_var, at);
                if (s->local(id, binding_limit)) break;
            }
        }
    }
    Vec<Symbol*> candidates;
    Symbol* sym = where->lookup(id, binding_limit, &candidates, qualified, at->mode.multi_helpers);
    if (!sym && (!qualified || where == &c.system)) {
        // Addr takes a designator without calling it. Unlike @, it ignores {$T+}.
        if (id == "addr") {
            expect("(");
            Expr e = expr::address(*this, nullptr);
            expect(")");
            e.untyped_address = true;
            return e;
        }
        if (builtin_facts(id)) sym = c.define(&c.system, nullptr, Role::Intrinsic, b.nothing, id);
    }
    if (!sym) {
        // The receiver type in a with statement may depend on a generic parameter.
        Independent report(c, withs.empty());
        where->unknown(at, nullptr, qualified, binding_limit);
    }
    if (sym->scope->members() && (sym->role == Role::Field || sym->role == Role::Property || sym->role == Role::Routine)) {
        Scope* frame = scope;
        while (frame && !frame->owner) frame = frame->parent;
        if (!frame) error(*at, "member requires an object");
        if (Symbol* self = frame->local("self"))
            return expr::member(*this, expr::symbol(*this, self, at), sym, at);
        // A static helper method has the extended type as its implicit receiver.
        Type* owner = frame->owner->kind == Kind::Helper ? frame->owner->base : frame->owner;
        Expr receiver(owner, expr::type_code(owner));
        receiver.is_type = frame->routine != nullptr;
        return expr::member(*this, std::move(receiver), sym, at);
    }
    if (sym->role == Role::Type) sym = where->type(at, generic_arity(true), binding_limit, qualified);
    Expr e = expr::symbol(*this, sym, at);
    if (candidates.size() > 1) {
        c.overload_sets.emplace_back(new Vec<Symbol*>(std::move(candidates)));
        e.candidates = c.overload_sets.back().get();
    }
    // Only indirect floating-point loads need an address register.
    if (e.lvalue && e.type->real() && sym->frame()) {
        if (sym->frame() != proc) e.demand.score |= 0x40;
        else for (const Param& p : proc->params)
            if (p.name == id && (p.pass == Pass::Var || p.pass == Pass::Out || p.pass == Pass::ConstRef))
                e.demand.score |= 0x40;
    }
    return e;
}

Expr Parser::field(Expr base, At name, bool type_query) {
    if (base.is_type && base.type->kind == Kind::Dynamic && name->text() == "create" &&
        !scope->member(base.type, name, binding_limit)) {
        Expr elements(b.set, Code());
        elements.array_constructor = true;
        elements.origin = name;
        if (take("(") && !take(")")) {
            do elements.rest.edit().items.push_back(expression(0, base.type->base)); while (take(","));
            expect(")");
        }
        return convert(std::move(elements), base.type);
    }
    // Extended has separate arithmetic rules but shares Double's helper scope.
    if (base.type == b.extended) base.type = b.dbl;
    // Untyped text takes its helper from the String mode at the use site.
    if (base.type == b.str && base.literal && !base.typed_text) {
        if (!name->mode.long_strings) {
            if (base.text.size() > 255) error(*name, "string constant exceeds the ShortString limit");
            base = convert(std::move(base), b.shortstr);
        } else if (name->mode.unicode_strings) base = convert(std::move(base), b.wide);
    }
    // Delphi automatically selects record members through a pointer. A
    // pointer to a scalar has its own helpers, distinct from the scalar's.
    if (base.type->kind == Kind::Pointer && name->mode.auto_deref && !base.untyped_address &&
        base.type->base && base.type->base->members)
        base = expr::dereference(*this, base);
    // Address literals use Pointer helpers even with typed addresses enabled.
    if (base.type == b.nil || base.address_literal) base = convert(std::move(base), b.ptr);
    if (name->word->folded->generic_routine) {
        auto* found = find_generic(name, base.type);
        if (found && (generic_arity(true) || (name->mode.implicit_generics && is("(") && !scope->member(base.type, name, binding_limit))))
            return generic_member(&base, found, name);
    }
    Symbol* sym = scope->member(base.type, name, binding_limit);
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

Expr Parser::primary(Type* expected, Designator context) {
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
    if ((is("type") && peek(1) == "of") || (is("string") && !at->mode.long_strings)) {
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
        Code list = cpp::braces(b.set);
        Expr e(b.set, Code());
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
        auto element = [&](const Expr& v) -> Code {
            if (v.is_type || !v.type->ordinal() || (e.set_element && !compatible_ordinal(e.set_element, v.type)))
                e.set_element = b.untyped;
            else if (!e.set_element) e.set_element = v.type;
            if (v.constant) return cpp::number(cpp::literal_int, u8(v.value));
            if (v.type->kind == Kind::Char && !v.type->wide) return cpp::cast("unsigned char", v.code);
            return v.code;
        };
        if (!take("]")) {
            do {
                auto item = expression();
                Code first = element(item);
                if (take("..")) {
                    has_range = true;
                    auto last = expression();
                    if (!item.type->ordinal() || !last.type->ordinal()) fail("expected ordinal range");
                    mark(item, last);
                    list = cpp::query(list, "add_range", {first, element(last)});
                    e.literal &= last.constant;
                } else {
                    mark(item, item);
                    if (item.type->ordinal()) list = cpp::query(list, "add", {first});
                    e.rest.edit().items.push_back(item);
                }
                e.literal &= item.constant;
            } while (take(","));
            expect("]");
        }
        if (has_range && e.set_element == b.untyped)
            error(*at, "set range requires compatible ordinal elements");
        e.code = list;
        e.array_constructor = !has_range;
        if (e.literal) e.text.assign(reinterpret_cast<const char*>(seen), sizeof seen);
        return e;
    }
    if (take("not") || take("+") || take("-")) {
        // In -200.Method, the sign belongs to the literal receiver.
        if (at->text() != "not" && (pos->kind == TK::Integer || pos->kind == TK::Real) && peek(1) == ".")
            return unary(at, primary());
        Expr value = unary(at, expression(4));
        value.invoked = false;
        return value;
    }
    if (take("@")) return expr::address(*this, expected);
    if (take("inherited")) {
        Scope* frame = scope;
        while (frame && !frame->owner) frame = frame->parent;
        if (!frame || !frame->owner->base || !frame->routine) error(*at, "inherited outside a derived method");
        auto* owner = frame->owner->base;
        Routine* current = frame->routine;
        bool named = pos->kind == TK::Id && !is("end") && !is("else") && !is("until");
        String id = named ? ident()->text() : current->name;
        bool helper = frame->owner->kind == Kind::Helper;
        // The extended type wins over parent helpers, which win over its ancestors.
        Symbol* s = helper ? scope->visible_member(owner, id) : scope->member(owner, id, binding_limit, at->mode.multi_helpers);
        if (helper && (!s || s->scope->owner != owner))
            if (auto* parent = scope->helper_member(frame->owner->parent_helper, id)) s = parent;
        if (!s && !named && !helper) {
            // A bare inherited in the first declaration of a method has no target.
            Expr empty(b.nothing, "(void)0");
            empty.invoked = true;
            return empty;
        }
        if (!s) error(*at, "unknown inherited method '" + id + "'");
        if (s->role == Role::Field) error(*at, "inherited requires a method or property");
        Expr e = expr::member(*this, expr::symbol(*this, frame->local("self"), at), s, at);
        // A helper's inherited call to the extended class still uses virtual dispatch.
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
        Type* t = real_constant_type(v);
        Expr e(t, real_code(v, t == b.single));
        e.real = v;
        e.literal = true;
        e.demand = {0, true, true};
        return e;
    }
    if (at->kind == TK::RoutineName) {
        ++pos;
        if (proc && proc->sym) return c.text(proc->sym->at->spelling());
        Module* unit = scope->module;
        if (!unit || unit->program) return c.text("$PASCALMAIN");
        String name = unit->name;
        for (char& ch : name) if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        bool final = unit->finalization && at >= unit->finalization.begin && at < unit->finalization.end;
        return c.text("$_" + name + (final ? "_$$_finalize$" : "_$$_init$"));
    }
    if (at->kind == TK::Text) {
        ++pos;
        const String& s = at->text();
        if (at->wide_text) {
            auto units = utf16_literal(s);
            Expr e = units.size() == 1 ? ordinal_value(b.wch, units[0]) : Expr(b.wide, c.literal(units));
            e.literal = e.demand.constant = true;
            e.text = s;
            return e;
        }
        if (s.size() != 1) {
            Expr e = c.text(s);
            e.byte_literal = true;
            return e;
        }
        Expr e = ordinal_value(b.ch, u8(s[0]));
        e.text = s;
        return e;
    }
    if (at->kind == TK::Id) return lookup(next(), context);
    fail("expected expression");
}

// Store captured variables in reference-counted boxes so they can outlive
// the enclosing routine.
Expr Parser::anonymous(At keyword) {
    if (!withs.empty()) error(*keyword, "an anonymous routine inside a with statement is unsupported");
    bool function = keyword->text() == "function";
    Routine* r = &c.routines.emplace_back();
    r->at = keyword;
    r->anonymous = r->nested = true;
    r->parent = proc;
    r->name = r->cpp = c.names ? c.names->prefix + "a" + std::to_string(++c.names->routines) : fresh_name("ps_anon");
    if (take("(")) r->params = parameters();
    r->result = b.nothing;
    if (function) {
        if (pos->kind == TK::Id && peek(1) == ":") r->operator_result = ident()->text();
        expect(":");
        r->result = signature_type(*this);
    }
    while (pos->kind == TK::Id && (is("cdecl") || is("stdcall") || is("register"))) r->convention = routine_convention(*this);
    {
        // Only declarations visible at the closure definition are in scope.
        FrozenOrder order(c, binding_limit);
        c.open_routine(scope, r);
        Parser body(c, r->scope, pos, end);
        body.binding_limit = binding_limit;
        body.declarations();
        r->binding_limit = binding_limit == UINT32_MAX ? c.binding_limit() : binding_limit;
        r->body = body.capture_body();
        pos = body.pos;
    }
    Expr e(c.type(Kind::Proc, keyword), Code());
    e.type->params = r->params;
    e.type->result = r->result;
    e.type->reference = true;
    e.type->bytes = 8;
    e.type->managed = true;
    e.type->convention = r->convention;
    c.use_type(e.type);
    e.origin = keyword;
    e.closure = r;
    e.code = cpp::acting(c.closure(r, e.type));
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
            if (!e.sym->property->indices.empty()) {
                expect("[");
                e.rest.edit().items = expr::arguments(*this, "]");
            }
            if (is(":=")) return e;
            e = expr::property(*this, std::move(e));
            e.property_field = e.lvalue;
            e.lvalue = false;
            continue;
        }
        // In "type of x(y)", a non-callable x means a cast of y to the type of x.
        if (context == Designator::TypeOf && is("(") && !routine && e.type->kind != Kind::Proc && !e.is_type) return e;
        if (type_query && e.is_type && !e.code && is("(")) fail("expected a type name for cast");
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
            // @F[I] takes the address of an element of F's result.
            if (e.sym->routine && (address || (expected && expected->kind == Kind::Proc)) &&
                !is("[") && !is("^") && !is(".")) {
                // Only nested procedural types store a frame pointer.
                bool framed = e.sym->routine->nested && !e.sym->routine->external;
                if (framed && !pos->mode.nested_procvars)
                    error(*(e.origin ? e.origin : pos), "cannot take the address of a nested routine");
                e.address = true;
                // Keep the symbol until overload resolution determines the callback type.
                e.untyped_address = address;
                if (!framed) c.reference(e.sym->routine);
                e.code = cpp::cast("void*", cpp::address(cpp::name(e.sym->routine)));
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
        // Type queries allow indexing and dereferencing a type without a value.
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
                    implicit = scope->active_helper(t, {}, binding_limit, pos->mode.multi_helpers);
                    if (!implicit) implicit = t->default_prop;
                }
            if (implicit) {
                // FPC allows [] even when the default property name is inaccessible.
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
            if (!e.lvalue && !e.property_field) fail("expected addressable expression");
            if (e.type->kind == Kind::Proc && !e.type->reference && pos->mode.classic_procvars) {
                // @ProcVar names the code pointer. Writing it preserves a bound receiver.
                Code slot = e.type->plain_code() ? e.code : cpp::field(e.code, false, "code");
                Code write = cpp::prefix('*', cpp::pointer_cast(b.ptr, cpp::address(slot)));
                e.code = cpp::place(cpp::cast("void*", slot), write);
                e.type = b.ptr;
                e.untyped_address = true;
                return e;
            }
            // Taking the address of a const parameter still yields a mutable pointer.
            Type* ptr = c.pointer(e.type, pos->mode.pointer_math);
            access(e, Access::Address);
            // The address of a string element doesn't detach a shared buffer.
            Expr ref(ptr, cpp::cast(ptr, cpp::address(e.type, e.readonly || cpp::detaches(e.code) ? e.code : e.target())));
            ref.storage = e.storage;
            ref.address_literal = true;
            ref.untyped_address = !pos->mode.typed_address;
            ref.demand.score = e.demand.score;
            return ref;
        }
        return e;
    }
}

Code Compiler::access_property(Type* owner, Code self, Symbol* prop, Type* as, Code value) {
    Parser p(*this, owner->members, prop->at, prop->at + 1);
    Expr e(prop->type, Code());
    e.sym = prop;
    e.owner = owner;
    e.type_receiver = prop->property->class_member && owner->kind == Kind::Class;
    e.rest.edit().receiver = e.type_receiver ? owner->class_table() : self;
    e.origin = prop->at;
    if (value) {
        Expr arg(prop->type, value, true);
        return p.scheduled(expr::property(p, std::move(e), &arg).code);
    }
    return p.scheduled(p.convert(expr::property(p, std::move(e)), as).code);
}

Expr Parser::expression(int min_precedence, Type* expected, Designator context) {
    At start = pos;
    Expr e = primary(expected, context);
    if (!e.origin) e.origin = start;
    // Skip implicit calls for resolved routine addresses.
    if (!e.address) e = postfix(std::move(e), expected, context);
    LiteralRun run{e};
    while (!done() && expr::precedence(pos) >= min_precedence) {
        At op = next();
        auto* uses = uses_in_statement;
        if (e.type == b.boolean && e.constant && !op->mode.bool_complete &&
            ((op->text() == "and" && !e.value) || (op->text() == "or" && e.value)))
            uses_in_statement = nullptr;
        Expr rhs = expression(expr::precedence(op) + 1);
        uses_in_statement = uses;
        // A declared operator still gets the first chance to bind.
        if (e.literal && rhs.literal && op->text() == "+" && !overloadable(op->text(), e.type, rhs.type) &&
            run.append(*this, rhs)) continue;
        run.finish(*this);
        if (e.prepared_call && rhs.constant && (op->text() == "shl" || op->text() == "shr"))
            e = prepared_unary(std::move(e), [&](Expr v) { return binary(op, std::move(v), rhs); });
        else e = binary(op, std::move(e), std::move(rhs));
    }
    run.finish(*this);
    if (!e.origin) e.origin = start;
    return e;
}

// Write interface results directly to locals or value parameters only
// if the call does not reference the destination.
static bool receives(const Expr& dest, const Expr& value) {
    Symbol* s = dest.sym;
    Routine* r = s && cpp::is(dest.code, s->cpp) ? s->frame() : nullptr;
    if (!r || cpp::mentions(value.code, s->cpp)) return false;
    for (const Param& p : r->params)
        if (p.name == s->name) return p.pass == Pass::Value;
    return true;
}

// Only a variable, field or element guarantees room for the full short string.
static bool within_variable(const Expr& e) {
    Code x = e.code;
    while ((x->op == Op::Field || x->op == Op::Index) && !(x->detail & Node::Pointer)) x = (*x)[0];
    if (x->op != Op::Name) return false;
    const Symbol* s = x->symbol;
    if (Routine* r = s->frame())
        for (const Param& p : r->params)
            if (p.name == s->name) return p.pass == Pass::Value;
    return s->role == Role::Var || s->role == Role::Result;
}

Assignment Parser::assignment(Expr dest, Expr value, At site) {
    At target = dest.origin ? dest.origin : pos;
    if (dest.readonly) error(*target, "cannot modify a read-only value");
    if (dest.sym && dest.sym->role == Role::Property) {
        if (dest.sym->property->writer.empty())
            error(*target, "property is read-only", dest.sym->at, "property declared here");
        auto setter = expr::property(*this, dest, &value);
        return {Assignment::Setter, std::move(dest), std::move(setter)};
    }
    if (dest.writable_bits()) {
        Expr rhs = convert(std::move(value), dest.type, false, site);
        rhs.code = cpp::method(dest.target(), "put", {rhs.code});
        return {Assignment::Setter, std::move(dest), std::move(rhs)};
    }
    if (!dest.writable()) error(*target, "expected writable assignment target");
    if (dest.type->kind == Kind::Open)
        error(*target, "cannot assign to an open array parameter as a whole");
    bool prepare = site->mode.delphi_order && dest.acts() && !value.demand.constant &&
        (dest.type->real() ? dest.demand.score >= 0x1c03 :
         (dest.type->ordinal() || dest.type->pointer()) && left_first(":=", dest.demand, value.demand));
    if (dest.sym && dest.sym == value.sym && !dest.acts() && !value.acts() && cpp::same(dest.code, value.code))
        warn_at(Warn::SelfAssign, *target, "'" + dest.sym->at->spelling() + "' is assigned to itself");
    access(dest, Access::Write);
    Expr rhs = convert(std::move(value), dest.type, false, site);
    if (rhs.releases && rhs.type->kind == Kind::Interface && !receives(dest, rhs)) rhs = hold(std::move(rhs));
    if (rhs.code->op == Op::Join && !cpp::changes(dest.code) && !(dest.code->facts & Fact::Split) && cpp::same(dest.code, cpp::first_part(rhs.code))) {
        // In-place concatenation can reuse the destination buffer.
        rhs.code = cpp::append(dest.code, rhs.code);
        return {Assignment::Setter, std::move(dest), std::move(rhs)};
    }
    if (rhs.type->kind == Kind::ShortString && !prepare && !within_variable(dest)) {
        Code text = operand(rhs), place = operand(dest, dest.target(), SlotFlag::Reference | SlotFlag::Inline);
        rhs.code = cpp::order({text, place}, cpp::call("ps_store_short", {place, text}));
        return {Assignment::Setter, std::move(dest), std::move(rhs)};
    }
    return {prepare ? Assignment::AddressFirst : Assignment::ValueFirst, std::move(dest), std::move(rhs)};
}

} // namespace Ftl::Pascal
