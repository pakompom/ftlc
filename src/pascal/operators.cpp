// MIT License, see LICENSE
#include "pascal/variants.h"

namespace Ftl::Pascal {
namespace {

bool relation(StringView op) {
    return op == "=" || op == "<>" || op == "<" || op == "<=" || op == ">" || op == ">=";
}

String operator_text(StringView op) {
    if (op == "=") return "==";
    if (op == "<>") return "!=";
    if (op == "and") return "&";
    if (op == "or") return "|";
    if (op == "xor" || op == "><") return "^";
    if (op == "shl") return "<<";
    if (op == "shr") return ">>";
    if (op == "div") return "/";
    if (op == "mod") return "%";
    return String(op);
}

IntType operand_type(const Expr& e) {
    return {u8(e.type->bytes), e.type->uns, e.constant, e.explicit_ordinal, e.nonnegative, e.value};
}

Optional<X87Bits> real_value(const Expr& e) {
    if (e.real) return e.real;
    if (!e.constant) return {};
    bool neg = !e.type->uns && e.value < 0;
    return x87_from_u64(neg ? 0 - u64(e.value) : u64(e.value), neg);
}

// Check binary80 directly to avoid double rounding. Below exponent -126,
// Single loses one significand bit per exponent step.
bool exact_single(X87Bits v) {
    if (v.zero()) return true;
    int exponent = (v.se & 0x7fff) - 16383;
    if (exponent < -149 || exponent > 127) return false;
    int keep = exponent < -126 ? exponent + 150 : 24;
    return (v.m << keep) == 0;
}

bool exact_double_scale(const Optional<X87Bits>& v) {
    if (!v || v->m != (u64{1} << 63)) return false;
    int exponent = (v->se & 0x7fff) - 16383;
    return exponent >= -1074 && exponent <= 1023;
}

// A constant that fits int needs no cast in arithmetic. Promotion gives the
// same type to every smaller operand.
bool plain_constant(const Expr& e) {
    return e.constant && fits_int(e.type, e.value);
}

Code char_value(const Expr& e) {
    return e.type->kind == Kind::Char && e.type->bytes == 1 ? cpp::cast("unsigned char", e.code) : e.code;
}

struct Operand {
    Code code;
    Native type;
    explicit Operand(const Expr& e) : code(char_value(e)), type(native(e.type)) {
        if (!plain_constant(e)) return;
        code = {std::to_string(e.value), e.value < 0 ? Level::Unary : Level::Primary};
        type = {4};
    }
    void to(const Type* t) {
        if (type == native(t)) return;
        code = cpp::cast(t->cpp, code);
        type = native(t);
    }
};

String pc24_tail(At at, X87Bits v, bool comparison) {
    double high = x87_to_f64(v);
    if (!std::isfinite(high)) error(*at, "LEGACYPC24 literal outside the Double exponent range");
    X87Bits low = real_residual(v, high);
    if (low.zero()) return "0.0";
    // Comparing a constant with a Double only requires the residual sign.
    if (comparison) return low.se & 0x8000 ? "-1.0" : "1.0";
    if (x87_cmp(low, x87_from_double(x87_to_f64(low))) != 0)
        error(*at, "LEGACYPC24 literal requires a wider exponent range");
    return real_code(low).text;
}

bool constant_compare(StringView op, bool eq, bool lt, bool gt) {
    if (op == "=") return eq;
    if (op == "<>") return !eq;
    if (op == "<") return lt;
    if (op == ">") return gt;
    if (op == "<=") return lt || eq;
    return gt || eq;
}

Expr negate_integer(Compiler& c, At at, const Expr& e) {
    if (at->mode.integer32 && e.type->bytes <= 4 && e.value == INT32_MIN)
        error(*at, "integer overflow in constant expression");
    // The magnitude of Low(Int64) is representable as a QWord.
    if (!e.type->uns && e.value == INT64_MIN) return c.integer_literal(at, __int128(1) << 63);
    return c.integer_literal(at, i64(0 - u64(e.value)));
}

// Fold constant shifts at 64 bits regardless of destination width.
// Only integer32 mode masks the constant shift count.
Expr fold_integer(Compiler& c, At at, Type* t, const Expr& left, const Expr& right) {
    StringView op = at->text();
    u64 a = u64(left.value), b = u64(right.value);
    if (op == "shl" || op == "shr") {
        if (at->mode.integer32) b &= t->bytes * 8 - 1;
        u64 bits = b >= 64 ? 0 : op == "shl" ? a << b : a >> b;
        // For subword operands, use the signedness of the 32-bit promotion.
        bool uns = left.type->bytes < 4 ? left.type->uns : left.unsigned_bits;
        return c.integer_literal(at, uns ? __int128(bits) : __int128(i64(bits)), uns);
    }
    if (op == "or" || op == "and" || op == "xor") {
        u64 bits = op == "or" ? a | b : op == "and" ? a & b : a ^ b;
        bool uns = t->uns || (op == "and" && (left.type == c.b.u64 || right.type == c.b.u64));
        return c.integer_literal(at, uns ? __int128(bits) : __int128(i64(bits)), uns);
    }
    bool divide = op == "div" || op == "mod";
    // Delphi integer mode promotes operands before folding div and mod.
    Type* tx = divide && !at->mode.integer32 ? left.type : t;
    Type* ty = divide && !at->mode.integer32 ? right.type : t;
    if (divide && at->mode.integer32 && t->bytes == 8 &&
        ((left.value < 0 && !left.type->uns) || (right.value < 0 && !right.type->uns)))
        tx = ty = c.b.i64;
    __int128 x = tx->uns ? __int128(a) : left.value;
    __int128 y = ty->uns ? __int128(b) : right.value;
    __int128 n;
    if (op == "+") n = x + y;
    else if (op == "-") n = x - y;
    else if (op == "*") {
        if (__builtin_mul_overflow(x, y, &n)) error(*at, "integer overflow in constant expression");
    } else if (divide) {
        if (!y) error(*at, "division by zero in constant expression");
        if (y == 1 || y == -1) {
            if (op == "mod") return ordinal_value(tx, 0, false);
            if (y == -1) return negate_integer(c, at, left);
            if (tx == left.type) return left;
            return ordinal_value(tx, left.value, false);
        }
        n = op == "div" ? x / y : x % y;
    } else error(*at, "invalid integer operation");
    if (at->mode.integer32 && t->bytes == 4 && (n < t->low || n > t->high))
        error(*at, "integer overflow in constant expression");
    return c.integer_literal(at, n);
}


} // namespace

Type* Parser::real_constant_type(X87Bits v) {
    return !pos->mode.pc24 && exact_single(v) ? b.single : b.extended;
}

Expr Parser::unary(At at, Expr e) {
    Type* t = e.type;
    if (e.prepared_call) return prepared_unary(std::move(e), [&](Expr v) { return unary(at, std::move(v)); });
    if (e.is_type || !t) error(*at, "expected operand of '" + at->text() + "'");
    if (overloadable(at->text(), t, t))
        if (auto overloaded = operator_call(at, at->text(), {e})) return std::move(*overloaded);
    if (t == b.variant) return variant::unary(*this, at, std::move(e));
    if (e.rest->borrow) {
        Expr source = e;
        String name = fresh("view");
        e.rest.edit().borrow.reset();
        e.code = cpp::call(name);
        e.rest.clear_write();
        source.lvalue = false;
        return project(unary(at, std::move(e)), {std::move(source)}, {name});
    }
    e.accessor_cost = min(255u, e.scalar_cost() + 1);
    e.accessor_projection = false;
    e.sym = nullptr;
    e.lvalue = false;
    e.rest.clear_write();
    if (at->text() == "not") {
        if (t->kind != Kind::Int && t->kind != Kind::Bool) error(*at, "expected integer or Boolean after 'not'");
        bool logical = t->kind == Kind::Bool;
        if (e.constant) {
            if (logical) return ordinal_value(t, e.value ? 0 : t->wide_bool() ? -1 : 1);
            return ordinal_value(t->uns && t->bytes == 8 ? b.u64 : b.i64, ~e.value, false);
        }
        e.code = cpp::prefix(logical ? '!' : '~', e.code);
        if (t->wide_bool()) e.code = cpp::prefix('-', e.code);
        // Both operators can produce a different type from their operand.
        if (logical ? t->cpp != "bool" : t->bytes < 4) e.code = cpp::cast(t->cpp, e.code, true);
        e.nonnegative = false;
        e.demand.score |= t->bytes == 8 ? 0xc00 : 0x44;
        return e;
    }
    if (!t->real() && t->kind != Kind::Int) error(*at, "expected numeric operand of '" + at->text() + "'");
    if (at->text() == "+") {
        if (!e.constant && t->kind == Kind::Int && t->bytes < 4 && at->mode.integer32) {
            e.type = b.i32;
            e.code = cpp::cast("int32_t", e.code, true);
            e.demand.score |= 0x40;
        }
        return e;
    }
    if (t->real()) {
        if (e.real) e.real->se ^= 0x8000;
        else e.demand.score |= 0x40;
        e.code = cpp::prefix('-', e.code);
        return e;
    }
    if (e.constant) return negate_integer(c, at, e);
    // Negate unsigned subword values as Cardinal. Negating a Cardinal requires Int64.
    Type* dest = b.i64;
    if (at->mode.integer32 && t->bytes <= 4) {
        if (t->uns && t->bytes < 4) dest = b.u32;
        else if (!t->uns && !e.nonnegative) dest = b.i32;
    }
    if (at->mode.overflow_check) {
        e.code = cpp::call("ps_checked_sub<" + dest->cpp + ">(0," + e.code.text + ")");
        e.effect = true;
    } else {
        // Generated code wraps on signed overflow.
        Operand value(e);
        value.to(dest);
        e.code = cpp::prefix('-', value.code);
    }
    e.type = dest;
    e.nonnegative = false;
    e.demand.score |= t->bytes == 8 ? 0xc00 : 0x40;
    return e;
}

String Concat::list() const {
    String out = "{";
    for (const auto& part : parts) out += part.code + ",";
    return out + "}";
}

Expr Parser::concatenate(Expr left, Expr right, Type* t) {
    if (left.literal && right.literal) {
        Expr out = c.text(left.text + right.text);
        out.typed_text = !t->wide && (left.typed_text || right.typed_text);
        return t->wide ? convert(std::move(out), t) : out;
    }
    auto plan = std::make_shared<Concat>();
    auto append = [&](Expr e) {
        bool effect = e.effect && !e.runtime_call;
        e = convert(std::move(e), t);
        // Save earlier values before evaluating an operand with side effects.
        if (effect)
            for (auto& part : plan->parts) {
                if (part.stable) continue;
                String name = fresh();
                plan->prefix += "auto " + name + "=" + part.code + ";";
                part = {std::move(name), true};
            }
        if (e.rest->concat) {
            plan->prefix += e.rest->concat->prefix;
            plan->parts.insert(plan->parts.end(), e.rest->concat->parts.begin(), e.rest->concat->parts.end());
        } else plan->parts.push_back({e.code.text, e.literal});
    };
    bool effect = left.effect || right.effect, runtime = (!left.effect || left.runtime_call) && (!right.effect || right.runtime_call);
    // For two operands, the reference compiler reads a simple left variable
    // after evaluating the right operand. Longer concatenations save it first.
    String late;
    if (left.lvalue && left.type == t && !left.effect && !left.rest->borrow && right.effect && !right.runtime_call && !right.rest->concat)
        late = left.code.text;
    append(std::move(left));
    append(std::move(right));
    String join = "ps_concat<" + String(t->wide ? "char16_t" : "char") + ">(";
    Code sum = cpp::call(join + plan->list() + ")");
    if (!late.empty()) {
        String name = fresh();
        sum = sequenced("auto " + name + "=" + plan->parts[1].code + ";", cpp::call(join + "{" + late + "," + name + "})"));
    } else if (!plan->prefix.empty()) sum = sequenced(plan->prefix, sum);
    Expr out(t, std::move(sum));
    out.effect = effect;
    out.runtime_call = effect && runtime;
    out.rest.edit().concat = std::move(plan);
    return out;
}

String object(const Expr& e) {
    // An outer cast from PsObject* back to the class changes nothing.
    if (e.type->kind == Kind::Class && !e.is_type) return e.code.text;
    return cpp::cast("PsObject*", e.code).text;
}

static bool address_kind(const Type* t) {
    return t->pointer() || t->kind == Kind::Proc || t->kind == Kind::Dynamic || t->kind == Kind::Interface;
}

// Type-check and lower a bound binary expression by operand type.
struct Operation {
    Parser& p;
    Compiler& c;
    const Builtins& b;
    const At at;
    const String& op;
    const Mode& mode;
    Expr &left, &right;
    Type *&l, *&r;
    String symbol; // C++ operator
    const bool cmp, boolean, lazy;
    bool first = false, saved = false, borrowed_offset = false, effect = false;
    Demand demand{};
    String prefix;

    [[noreturn]] void invalid() const { error(*at, "incompatible operands for '" + op + "'"); }
    Expr convert(Expr e, Type* t) { return p.convert(std::move(e), t); }
    Code infix(const Code& x, const Code& y) const { return cpp::infix(x, symbol, y); }
    Expr result(Type* t, Code code) const {
        if (!prefix.empty()) code = p.sequenced(prefix, code);
        Expr out(t, std::move(code));
        out.effect = effect;
        out.static_value = left.is_constant() && right.is_constant();
        if ((l->ordinal() || l->pointer()) && (r->ordinal() || r->pointer()) &&
            (t->ordinal() || t->pointer()))
            out.accessor_cost = min(255u, left.scalar_cost() + right.scalar_cost() + 1);
        out.demand = demand;
        return out;
    }
    bool raw_pointer(const Expr& e) const { return e.type == b.ptr || e.type == b.nil || e.untyped_address; }
    void check_pointers(bool ordered) const {
        if (raw_pointer(left) || raw_pointer(right) || same_storage(l, r) ||
            object_upcast(l, r) || object_upcast(r, l)) return;
        // Delphi allows ordering unrelated pointers with pointer math enabled.
        if (ordered && mode.delphi && (mode.pointer_math || (l->pointer_math && r->pointer_math))) return;
        error(*at, "incompatible operands for '" + op + "': '" + display_type(l) + "' and '" + display_type(r) + "'");
    }

    Expr type_test(), membership(), coordinates(), join_arrays(), sets(), text();
    Expr compare_addresses(), offset_pointer(), reals(), compare_ordinals(), logic(), integers(), variants();
    Expr emit(bool real);
};

Expr Operation::type_test() {
    if (left.is_type) invalid();
    if (l->kind != Kind::Class && l->kind != Kind::Nil && l->kind != Kind::Interface) invalid();
    if (r->kind == Kind::Interface && right.is_type) {
        if (r->guid.empty()) error(*at, "interface '" + display_type(r) + "' has no GUID to ask for");
        if (l->kind == Kind::Interface && (l->raw_interface || r->raw_interface)) error(*at, "a CORBA interface cannot be asked for another one");
        String iid = r->interface_id();
        String args = "(" + object(left) + "," + iid + ")";
        if (op == "is") return result(b.boolean, cpp::call("ps_supports" + args));
        effect = true;
        Expr out = result(r, cpp::call((l->kind == Kind::Interface ? "ps_other_interface<" : "ps_class_interface<") + r->cpp + ">" + args));
        out.interface_result = !r->raw_interface;
        return p.hold(std::move(out));
    }
    Type* target = r->kind == Kind::ClassRef ? r->base : r;
    if (!target || target->kind != Kind::Class || (!right.is_type && r->kind != Kind::ClassRef)) invalid();
    if (l->kind == Kind::Class && !inherits(l, target, p.binding_limit) && !inherits(target, l, p.binding_limit)) invalid();
    if (op == "is" && right.is_type && c.active_module) {
        c.active_module->class_tests.push_back(target);
        return result(b.boolean, cpp::call(target->tag + "_is(" + object(left) + ")"));
    }
    String table = right.is_type ? target->vmt() : right.code.text;
    String args = "(" + object(left) + "," + table + ")";
    if (op == "is") return result(b.boolean, cpp::call("ps_is" + args));
    effect = true;
    return result(target, cpp::cast(target->cpp, cpp::call("ps_as" + args)));
}

Expr Operation::membership() {
    if (!l->ordinal() || r->kind != Kind::Set) invalid();
    if (Type* element = right.set_base(b.set); element && !compatible_ordinal(l, element)) invalid();
    // Set membership tests narrow wide integers to 32 bits, preserving signedness.
    if (l->kind == Kind::Int && l->bytes > 4) {
        left = convert(std::move(left), c.integer(4, l->uns));
        effect |= mode.range_check;
    }
    if (p.constant_context && left.constant && !right.text.empty()) {
        u64 n = u64(left.value);
        return ordinal_value(b.boolean, n < 256 && (u8(right.text[n / 8]) & (1u << (n % 8))), false);
    }
    Code value = char_value(left);
    if (r == b.set && right.text.size() == 32 && !right.effect) {
        // Use range checks for up to two runs and the constant bitmap otherwise.
        auto member = [&](unsigned i) { return u8(right.text[i / 8]) & (1u << (i % 8)); };
        unsigned lo[2], hi[2], n = 0;
        for (unsigned i = 0; i < 256; ++i) {
            if (!member(i)) continue;
            if (n == 2) { ++n; break; }
            lo[n] = i;
            while (i + 1 < 256 && member(i + 1)) ++i;
            hi[n++] = i;
        }
        // FPC folds membership in [] before evaluating the left operand.
        if (!n) return ordinal_value(b.boolean, 0, false);
        Code x = cpp::cast("uint32_t", value);
        if (n > 1) x = p.capture(prefix, left, l, x);
        auto range = [&](unsigned j) {
            Code start = cpp::call(std::to_string(lo[j]));
            if (hi[j] == lo[j]) return cpp::infix(x, "==", start);
            return cpp::infix(lo[j] ? cpp::infix(x, "-", start) : x, "<=", cpp::call(std::to_string(hi[j] - lo[j])));
        };
        if (n == 1) return result(b.boolean, range(0));
        if (n == 2) return result(b.boolean, cpp::infix(range(0), "||", range(1)));
        String bit = x.primary(); // a name
        return result(b.boolean, Code(bit + "<256&&((uint8_t)" + quoted(right.text) + "[" + bit + ">>3]&1u<<(" + bit + "&7))!=0", Level::LogAnd));
    }
    return result(b.boolean, cpp::call(right.code.primary() + ".has(" + value.text + ")"));
}

Expr Operation::coordinates() {
    // Compare the fields of built-in coordinate types to exclude record padding.
    Module* m = l->members->module;
    if (!m || !m->builtin || m->name != "types" ||
        (l->name != "tpoint" && l->name != "trect" && l->name != "tsize")) invalid();
    String compare;
    for (Symbol* field : l->fields) {
        if (field->variant > 0) continue;
        if (!compare.empty()) compare += "&&";
        compare += "a." + field->cpp + "==b." + field->cpp;
    }
    String args = "const " + l->cpp + "& a,const " + l->cpp + "& b";
    Code eq = cpp::call("[](" + args + "){return " + compare + ";}(" + left.code.text + "," + right.code.text + ")");
    return result(b.boolean, op == "=" ? eq : cpp::prefix('!', eq));
}

Expr Operation::join_arrays() {
    Type* t = l->kind == Kind::Dynamic ? l : r;
    String first = convert(std::move(left), t).code.text;
    return result(t, cpp::call("ps_concat(" + first + "," + convert(std::move(right), t).code.text + ")"));
}

Expr Operation::sets() {
    if (l->kind != Kind::Set || r->kind != Kind::Set ||
        !(op == "+" || op == "-" || op == "*" || op == "><" || op == "=" ||
          op == "<>" || op == "<=" || op == ">=")) invalid();
    Type *a = left.set_base(b.set), *b_elem = right.set_base(b.set);
    if (a == b.untyped || b_elem == b.untyped || (a && b_elem && !compatible_ordinal(a, b_elem))) invalid();
    // Difference fits the left operand type. Intersection fits either type.
    // Other operations require a common type covering both operands.
    auto holds = [&](Type* t, const Expr& e) {
        i64 first = e.type->first_bit, last = first + 8 * e.type->bytes - 1;
        if (e.type == b.set && e.text.size() == 32) {
            while (first <= last && !(u8(e.text[first / 8]) >> (first % 8) & 1)) ++first;
            while (first <= last && !(u8(e.text[last / 8]) >> (last % 8) & 1)) --last;
        } else if (e.type == b.set && e.set_element && e.set_element->kind == Kind::Enum) {
            last = min(last, e.set_element->high);
        }
        return first > last || (first >= t->first_bit && last < t->first_bit + 8 * t->bytes);
    };
    Type* t = b.set;
    if (op == "-") t = l;
    else if (op == "*") t = l->bytes <= r->bytes ? l : r;
    else if (r != b.set && holds(r, left) && (l == b.set || l->bytes < r->bytes || !holds(l, right))) t = r;
    else if (l != b.set && holds(l, right)) t = l;
    Code x = l == t ? left.code : cpp::call(t->cpp + "(" + left.code.text + ")");
    Code y = r == t ? right.code : cpp::call(t->cpp + "(" + right.code.text + ")");
    auto out = result(cmp ? b.boolean : t, infix(x, y));
    if (!cmp) out.set_element = a ? a : b_elem;
    // Fold identical set types only. Narrowing a 256-bit constructor can drop bits.
    if (p.constant_context && l == r && !left.text.empty() && !right.text.empty()) {
        if (cmp && (op == "=" || op == "<>"))
            return ordinal_value(b.boolean, (left.text == right.text) == (op == "="), false);
        for (usize i = 0; i < left.text.size(); ++i) {
            u8 x = left.text[i], y = right.text[i];
            if (cmp) {
                if ((op == "<=" ? x & ~y : y & ~x) != 0) return ordinal_value(b.boolean, 0, false);
            } else out.text += char(op == "+" ? x | y : op == "-" ? x & ~y : op == "*" ? x & y : x ^ y);
        }
        if (cmp) return ordinal_value(b.boolean, 1, false);
    }
    return out;
}

Expr Operation::text() {
    if ((!cmp && op != "+") || !l->text() || !r->text()) invalid();
    // Compare ShortString literals at full length before truncation.
    if (cmp)
        for (Expr* e : {&left, &right})
            if (e->literal && e->type->kind == Kind::ShortString) *e = c.text(e->text);
    l = left.type, r = right.type;
    if (cmp && l->kind == Kind::ShortString && r->kind == Kind::ShortString)
        return result(b.boolean, infix(cpp::call(left.code.primary() + ".compare(" + right.code.text + ")"), "0"));
    if (cmp && (op == "=" || op == "<>")) {
        // Empty managed strings have a nil data pointer.
        bool empty_left = left.literal && left.text.empty(), empty_right = right.literal && right.text.empty();
        const Expr& other = empty_left ? right : left;
        if (empty_left != empty_right && other.type->kind == Kind::String)
            return result(b.boolean, infix(cpp::call(other.code.primary() + ".raw()"), "nullptr"));
    }
    Type* t = l->wide_text() || r->wide_text() ? b.wide : b.str;
    Expr x = convert(left, t), y = convert(right, t);
    return result(cmp ? b.boolean : t, infix(x.code, y.code));
}

Expr Operation::compare_addresses() {
    if (!address_kind(l) || !address_kind(r)) invalid();
    bool equality = op == "=" || op == "<>";
    if (!equality && ((l != b.nil && l->kind != Kind::Pointer) || (r != b.nil && r->kind != Kind::Pointer)))
        invalid();
    if (!equality && !mode.extended_syntax) error(*at, "pointer ordering requires extended syntax");
    if (l->kind == Kind::Pointer && r->kind == Kind::Pointer) check_pointers(!equality);
    if ((l->kind == Kind::Dynamic && r->kind != Kind::Dynamic && r != b.nil) ||
        (r->kind == Kind::Dynamic && l->kind != Kind::Dynamic && l != b.nil)) invalid();
    if (l != b.nil && r != b.nil && l != b.ptr && r != b.ptr) {
        Kind lk = left.is_type ? Kind::ClassRef : l->kind;
        Kind rk = right.is_type ? Kind::ClassRef : r->kind;
        if (lk != rk && !left.untyped_address && !right.untyped_address) invalid();
        if (lk == rk && (lk == Kind::Class || lk == Kind::ClassRef)) {
            Type* a = l->kind == Kind::ClassRef ? l->base : l;
            Type* b = r->kind == Kind::ClassRef ? r->base : r;
            if (!inherits(a, b, p.binding_limit) && !inherits(b, a, p.binding_limit)) invalid();
        }
    }
    if (left.numeric_address && right.numeric_address) {
        u64 a = left.value, z = right.value;
        return ordinal_value(b.boolean, constant_compare(op, a == z, a < z, a > z), false);
    }
    auto fat = [](Type* t) { return t->kind == Kind::Proc && !t->plain_code(); };
    if (fat(l) || fat(r)) {
        if (op != "=" && op != "<>") invalid();
        if (!fat(l)) swap(left, right);
        symbol = "==";
        Code eq = infix(left.code, right.code);
        return result(b.boolean, op == "=" ? eq : cpp::prefix('!', eq));
    }
    // C++ compares two pointers of the same type, and any pointer with nil.
    auto plain = [&](const Expr& e) { return !e.is_type && e.type->pointer(); };
    if (equality && plain(left) && plain(right) && (l == b.nil || r == b.nil || l->cpp == r->cpp))
        return result(b.boolean, infix(left.code, right.code));
    auto addr = [&](const Expr& e) {
        return cpp::cast("uintptr_t", e.type->kind == Kind::Dynamic ? cpp::call(e.code.primary() + ".raw()") : e.code);
    };
    return result(b.boolean, infix(addr(left), addr(right)));
}

Expr Operation::offset_pointer() {
    if (!mode.extended_syntax) error(*at, "pointer arithmetic requires extended syntax");
    if ((l->kind == Kind::Pointer || l == b.nil) && (r->kind == Kind::Pointer || r == b.nil)) {
        if (op != "-") invalid();
        check_pointers(false);
        // FPC divides by the right operand's element size (1 for raw pointers and nil).
        Code bytes = cpp::infix(cpp::cast("uintptr_t", left.code), "-", cpp::cast("uintptr_t", right.code));
        Code count = cpp::cast(b.i64->cpp, bytes);
        if (!raw_pointer(right)) count = cpp::infix(count, "/", "(int64_t)sizeof(" + r->base->cpp + ")");
        Expr diff = result(b.i64, count);
        diff.static_value = false; // pointer differences are not Pascal constant expressions
        return diff;
    }
    if (l->kind != Kind::Pointer) {
        if (op == "-") invalid();
        swap(left, right);
        swap(l, r);
        first = !first;
    }
    if (r->kind != Kind::Int || l->kind != Kind::Pointer) invalid();
    if (left.untyped_address) l = b.ptr;
    if (!mode.pointer_math && !l->pointer_math && l->base != b.ch)
        error(*at, "arithmetic on '" + display_type(l) + "' requires {$POINTERMATH ON}");
    if (left.numeric_address && right.constant) {
        u64 step = u64(right.value) * (l == b.ptr ? 1 : max<i64>(1, type_bytes(l->base)));
        u64 address = u64(left.value) + (op == "-" ? -step : step);
        Expr out = result(l, cpp::cast(l->cpp, cpp::call(std::to_string(address) + "ULL")));
        out.numeric_address = true;
        out.value = i64(address);
        return out;
    }
    Code x = l == b.ptr ? cpp::cast("unsigned char*", left.code) : left.code;
    Code sum = infix(x, plain_constant(right) ? Operand(right).code : right.code);
    Expr out = result(l, l == b.ptr || left.type != l ? cpp::cast(l->cpp, sum) : sum);
    if (borrowed_offset) {
        out.rest.edit().borrow = left.rest->borrow->offset(l, std::move(right.code.text), op == "-", !first);
        if (saved) out.code = out.rest->borrow->project(p, l);
    }
    return out;
}

Expr Operation::reals() {
    // Currency and integer operands use fixed-point arithmetic except for "/".
    bool exact = (l->currency || r->currency) && (l->currency || l->kind == Kind::Int) && (r->currency || r->kind == Kind::Int);
    if ((l->kind != Kind::Int && !l->real()) || (r->kind != Kind::Int && !r->real()) ||
        (!cmp && op != "+" && op != "-" && op != "*" && op != "/" && !(exact && (op == "div" || op == "mod")))) invalid();
    auto x = real_value(left), y = real_value(right);
    // Only floating-point operands other than Currency determine precision.
    auto wide_real = [](Type* t) { return t->real() && !t->currency && t->bytes == 8; };
    bool single = !mode.pc24 && !mode.excess_precision && !wide_real(l) && !wide_real(r) &&
        ((l->real() && !l->currency) || (r->real() && !r->currency));
    if (x && y) {
        if (cmp) {
            int sign = x87_cmp(*x, *y);
            return ordinal_value(b.boolean, constant_compare(op, sign == 0, sign == 2, sign == 1));
        }
        X87Bits folded;
        if (mode.pc24) {
            if (!x87_fold(op[0], *x, *y, &folded)) error(*at, "invalid constant real operation");
        } else {
            double a = x87_to_f64(*x), d = x87_to_f64(*y);
            double value = op == "+" ? a + d : op == "-" ? a - d : op == "*" ? a * d : a / d;
            folded = x87_from_double(single ? double(float(value)) : value);
        }
        Expr out(single ? b.single : b.extended, real_code(folded, single));
        out.real = folded;
        out.demand = {0, true, true};
        return out;
    }
    if (exact && op != "/")
    {
        // Avoid overflow from scaling the integer factor by 10000.
        auto scaled = [&](Expr& e) { return op == "*" && !e.type->currency ? cpp::cast("int64_t", e.code) : convert(e, b.currency).code; };
        Code a = scaled(left), d = scaled(right);
        if ((op == "+" || op == "-" || op == "*") && mode.overflow_check) return result(b.currency, cpp::call("ps_currency_checked<'" + op + "'>(" + a.text + "," + d.text + ")"));
        return result(cmp ? b.boolean : b.currency, op == "*" && !l->currency ? infix(d, a) : infix(a, d));
    }
    // For runtime equality tests, round the real operand to Currency.
    if ((op == "=" || op == "<>") && (l->currency || r->currency) && !x && !y)
        return result(b.boolean, infix(convert(left, b.currency).code, convert(right, b.currency).code));
    // One operand of the result type is enough to convert the other. Currency
    // only converts explicitly.
    auto compute = [&](Code x, Code y, Native type) {
        const char* name = type.bytes == 4 ? "float" : "double";
        if (l->currency || (native(l) != type && native(r) != type)) x = cpp::cast(name, x);
        if (r->currency) y = cpp::cast(name, y);
        return infix(x, y);
    };
    Code xa = left.code, ya = right.code;
    if (single) return result(cmp ? b.boolean : b.single, compute(xa, ya, {4, false, true}));
    if (l->currency) xa = cpp::cast("double", xa);
    if (r->currency) ya = cpp::cast("double", ya);
    if (mode.pc24) {
        String xt = x ? pc24_tail(left.origin ? left.origin : at, *x, cmp) : "0.0";
        String yt = y ? pc24_tail(right.origin ? right.origin : at, *y, cmp) : "0.0";
        bool split = xt != "0.0" || yt != "0.0";
        if (cmp && split) {
            if (op == ">" || op == ">=") {
                swap(xa, ya);
                swap(xt, yt);
                symbol[0] = '<';
            }
            return result(b.boolean, infix(cpp::call("ps_pc_cmp(" + xa.text + "," + ya.text + "," + xt + "," + yt + ")"), "0"));
        }
        // Convert to Single only when exact. Promote larger integers to Double.
        auto promote = [](Code& code, Type* t, const Optional<X87Bits>& value) {
            if (value) code = real_code(*value, exact_single(*value));
            else if (t->kind == Kind::Int) code = cpp::cast(t->bytes <= 2 ? "float" : "double", code);
        };
        promote(xa, l, x);
        promote(ya, r, y);
        if (cmp) return result(b.boolean, infix(xa, ya));
        // Scaling by a power of two does not affect rounding near a Single midpoint.
        if ((op == "*" && exact_double_scale(x)) ||
            ((op == "*" || op == "/") && exact_double_scale(y)))
            return result(b.extended, cpp::cast("float", infix(xa, ya)));
        String fn = op == "+" ? "add" : op == "-" ? "sub" : op == "*" ? "mul" : "div";
        if (mode.compact) fn = "shared_" + fn;
        String tails = split ? "," + xt + "," + yt : "";
        return result(b.extended, cpp::call("ps_pc_" + fn + "(" + xa.text + "," + ya.text + tails + ")"));
    }
    // Preserve the first wide real operand's declared type, e.g. TDateTime.
    Type* named = wide_real(l) ? l : r;
    if (!wide_real(named) || !named->alias_of) named = b.extended;
    return result(cmp ? b.boolean : named, compute(xa, ya, {8, false, true}));
}

Expr Operation::compare_ordinals() {
    if (l->wide_bool()) left = convert(std::move(left), l = b.boolean);
    if (r->wide_bool()) right = convert(std::move(right), r = b.boolean);
    if (left.constant && right.constant) {
        bool xn = !l->uns && left.value < 0, yn = !r->uns && right.value < 0;
        bool lt = xn != yn ? xn : u64(left.value) < u64(right.value);
        bool eq = xn == yn && left.value == right.value;
        return ordinal_value(b.boolean, constant_compare(op, eq, lt, !lt && !eq));
    }
    if (l->cpp == r->cpp && (op == "=" || op == "<>") && !left.constant && !right.constant)
        return result(b.boolean, infix(left.code, right.code));
    Operand x(left), y(right);
    // Widen if the common type is unsigned and an operand can be negative.
    auto signed_value = [](const Operand& v, const Expr& e) {
        return !v.type.uns && !e.type->uns && !(plain_constant(e) && e.value >= 0);
    };
    if (common(x.type, y.type).uns && (signed_value(x, left) || signed_value(y, right))) {
        bool full = x.type == Native{8, true} || y.type == Native{8, true};
        x.code = cpp::cast(full ? "__int128" : "int64_t", x.code);
    }
    return result(b.boolean, infix(x.code, y.code));
}

Expr Operation::logic() {
    if (left.constant && right.constant) {
        bool x = left.value, y = right.value;
        return ordinal_value(b.boolean, op == "and" ? x && y : op == "or" ? x || y : x != y);
    }
    if (lazy) symbol = op == "and" ? "&&" : "||";
    else if (op == "xor") symbol = "!=";
    auto truth = [](const Expr& e) { return e.type->cpp == "bool" ? e.code : cpp::cast("bool", e.code); };
    Code value = infix(truth(left), truth(right));
    Expr out = result(b.boolean, lazy || op == "xor" ? value : cpp::cast("bool", value));
    if (l->wide_bool() && r->wide_bool()) return convert(std::move(out), l->bytes >= r->bytes ? l : r);
    return out;
}

Expr Operation::integers() {
    if (l->kind != Kind::Int) invalid();
    bool shift = op == "shr" || op == "shl";
    bool arithmetic = op == "+" || op == "-" || op == "*";
    bool divide = op == "div" || op == "mod";
    if (!shift && !arithmetic && !divide && op != "and" && op != "or" && op != "xor") invalid();
    IntType width = integer_result(op, operand_type(left), operand_type(right), mode.integer32);
    Type* t = c.integer(width.bytes, width.uns);
    if (left.constant && right.constant) return fold_integer(c, at, t, left, right);
    String checked = mode.overflow_check ? "true" : "false";
    String args = "<" + t->cpp + ">(" + left.code.text + "," + right.code.text;
    auto arithmetic_result = [&](Code code) {
        Expr value = result(t, std::move(code));
        value.nonnegative = width.nonnegative;
        return value;
    };
    if (divide) {
        if (right.constant) {
            // Only zero and signed -1 can trap. Check the divisor at the
            // promoted width used by the runtime operation.
            u64 mask = ~u64{0} >> (64 - 8 * t->bytes);
            u64 divisor = u64(right.value) & mask;
            if (divisor && (t->uns || divisor != mask)) {
                Operand x(left), y(right);
                x.to(t);
                if (common(x.type, y.type) != native(t)) y.to(t);
                return arithmetic_result(infix(x.code, y.code));
            }
        }
        effect = true;
        return arithmetic_result(cpp::call("ps_divmod" + args + (op == "mod" ? ",true," : ",false,") + checked + ")"));
    }
    if (mode.overflow_check && arithmetic) {
        effect = true;
        String fn = op == "+" ? "add" : op == "-" ? "sub" : "mul";
        return arithmetic_result(cpp::call("ps_checked_" + fn + args + ")"));
    }
    // Generated code wraps on signed overflow, so C++ computes the same bits
    // in either signedness. Cast only where its result type would differ.
    Operand x(left), y(right);
    if (shift) {
        int mask = width.bytes * 8 - 1;
        y.code = right.constant ? cpp::call(std::to_string(right.value & mask))
                                : cpp::infix(y.code, "&", cpp::call(std::to_string(mask)));
        // Shr fills with zeros even for negative values.
        x.to(op == "shr" ? c.integer(width.bytes, true) : t);
        Code bits = infix(x.code, y.code);
        return arithmetic_result(x.type == native(t) ? bits : cpp::cast(t->cpp, bits, true));
    }
    if (common(x.type, y.type).bytes < width.bytes) x.to(t);
    Code value = infix(x.code, y.code);
    bool exact = t->bytes >= 4 && common(x.type, y.type) == native(t);
    return arithmetic_result(exact ? value : cpp::cast(t->cpp, value, true));
}

Expr Operation::variants() {
    Expr value = variant::binary(p, at, std::move(left), std::move(right));
    effect = true;
    return result(value.type, std::move(value.code));
}

Expr Operation::emit(bool real) {
    if (l == b.variant || r == b.variant) return variants();
    if (op == "is" || op == "as") return type_test();
    if (left.is_type && !(cmp && l->kind == Kind::Class)) invalid();
    if (right.is_type && !(cmp && r->kind == Kind::Class)) invalid();
    if (op == "in") return membership();
    if ((op == "=" || op == "<>") && l == r && l->kind == Kind::Record && l->members) return coordinates();
    if (op == "+" && mode.array_operators && (l->kind == Kind::Dynamic || r->kind == Kind::Dynamic)) return join_arrays();
    if (l->kind == Kind::Set || r->kind == Kind::Set) return sets();
    bool array_compare = cmp && (l->kind == Kind::Array || r->kind == Kind::Array);
    if (l->str() || r->str() || ((op == "+" || array_compare) && l->text() && r->text())) return text();
    if (cmp && (address_kind(l) || address_kind(r))) return compare_addresses();
    if ((op == "+" || op == "-") && (l->kind == Kind::Pointer || r->kind == Kind::Pointer || l == b.nil)) return offset_pointer();
    if (real) return reals();
    if (!compatible_ordinal(l, r)) invalid();
    if (cmp) return compare_ordinals();
    if (boolean && (op == "and" || op == "or" || op == "xor")) return logic();
    return integers();
}

Expr Parser::binary(At at, Expr left, Expr right) {
    const String& op = at->text();
    const Mode& mode = at->mode;
    if (left.bare_routine() || (mode.delphi && left.type && left.type->kind == Kind::Proc && !left.is_type))
        left = call(std::move(left), {});
    if (right.bare_routine() || (mode.delphi && right.type && right.type->kind == Kind::Proc && !right.is_type))
        right = call(std::move(right), {});
    left = hold(std::move(left));
    right = hold(std::move(right));
    Type *l = left.type, *r = right.type;
    if (!l || !r) error(*at, "missing operand for '" + op + "'");
    bool variant = l == b.variant || r == b.variant;
    if (op == "**" || overloadable(op, l, r))
        if (auto overloaded = operator_call(at, op, {left, right})) return std::move(*overloaded);
    if (op == "**" && !variant) error(*at, "no matching '**' operator for '" + display_type(l) + "' and '" + display_type(r) + "'");
    // Convert array constructors early so temporary storage uses the array type.
    if (op == "+" && mode.array_operators) {
        if (left.array_constructor && r->kind == Kind::Dynamic) left = convert(std::move(left), l = r);
        else if (right.array_constructor && l->kind == Kind::Dynamic) right = convert(std::move(right), r = l);
    }
    bool cmp = relation(op);
    bool boolean = l->kind == Kind::Bool && r->kind == Kind::Bool;
    bool lazy = boolean && !mode.bool_complete && (op == "and" || op == "or");
    bool real = l->real() || r->real() || op == "/";
    auto wide_int = [](const Expr& e) {
        return e.type->kind == Kind::Int && e.type->bytes == 8 && !e.demand.bound && !e.demand.narrow_result;
    };
    bool wide = wide_int(left) || wide_int(right);
    bool effect = left.effect || right.effect;
    Demand a = left.demand, d = right.demand;
    a.constant |= left.constant || left.literal || bool(left.real);
    d.constant |= right.constant || right.literal || bool(right.real);
    if (real) {
        if (!l->real() && !a.constant) a.score |= 0x41;
        if (!r->real() && !d.constant) d.score |= 0x41;
    }
    Demand demand = binary_demand(op, a, d, real, wide);
    demand.narrow_result = !real && !cmp && !wide;
    a.constant |= left.is_constant();
    d.constant |= right.is_constant();

    // Save the first operand across side effects unless evaluation short-circuits.
    String prefix;
    // Pointer offsets use source order even under Delphi register-pressure rules.
    bool offset = (op == "+" || op == "-") &&
        ((l->kind == Kind::Pointer && r->kind == Kind::Int) ||
         (r->kind == Kind::Pointer && l->kind == Kind::Int));
    bool first = offset || !mode.delphi_order || left_first(op, a, d, real, wide);
    if (!lazy && ((left.rest->borrow && left.rest->borrow->access == Projection::Access::Expression) ||
                  (right.rest->borrow && right.rest->borrow->access == Projection::Access::Expression))) {
        Expr x = left, y = right;
        String xn = fresh("left"), yn = fresh("right");
        left.rest.edit().borrow.reset();
        right.rest.edit().borrow.reset();
        left.code = cpp::call(xn);
        right.code = cpp::call(yn);
        // Capture operand values even when a projection refers to an lvalue.
        x.lvalue = y.lvalue = false;
        Expr out = binary(at, std::move(left), std::move(right));
        if (first) return project(std::move(out), {std::move(x), std::move(y)}, {xn, yn});
        return project(std::move(out), {std::move(y), std::move(x)}, {yn, xn});
    }
    if (op == "+" && first && (l->str() || r->str() || (l->text() && r->text())) &&
        l->text() && r->text() && !left.is_type && !right.is_type) {
        Expr out = concatenate(std::move(left), std::move(right), l->wide_text() || r->wide_text() ? b.wide : b.str);
        out.demand = demand;
        return out;
    }
    bool sequence = effect && !lazy && !a.constant && !d.constant && !left.is_type && !right.is_type;
    bool borrowed_offset = offset && (l->kind == Kind::Pointer ? left.rest->borrow && !left.lvalue
                                                               : right.rest->borrow && !right.lvalue);
    if (sequence && !borrowed_offset) {
        Expr& e = first ? left : right;
        e.code = capture(prefix, e, e.type, e.code);
    }
    return Operation{*this, c, b, at, op, mode, left, right, l, r, operator_text(op), cmp, boolean, lazy,
                     first, sequence, borrowed_offset, effect, demand, std::move(prefix)}.emit(real);
}

} // namespace Ftl::Pascal
