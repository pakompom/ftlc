// MIT License, see LICENSE
#pragma once

#include "front/ldouble.h"
#include "pascal/code.h"

namespace Ftl::Pascal {

// Model Delphi evaluation order using register pressure before lowering
// conversions and runtime calls. These scores don't affect the target ABI.
struct Demand {
    u16 score = 0;
    bool extended = false;
    bool constant = false;
    bool bound = false; // Untyped array bound has Delphi Integer demand.
    bool calllike = false; // Captured before a later saved inline.
    bool selector = false; // Conditional inline result is itself saved.
    bool narrow_result = false; // Delphi32 intermediate promoted on this target.
    bool string_length = false; // Remains capturable through integer casts.
};

struct Argument {
    Demand demand;
    bool reg = true; // Eligible for a Delphi register, including var/out.
    bool real = false; // A real value, excluding var/out.
    bool target = false; // An indirect callee is queued after its arguments.
};

inline Vec<usize> argument_order(const Vec<Argument>& args, unsigned reserved = 0, bool cdecl = false) {
    Vec<usize> order, registers;
    if (cdecl) {
        for (usize i = args.size(); i; --i) order.push_back(i - 1);
        return order;
    }
    for (usize i = 0; i < args.size(); ++i) {
        if (args[i].target || (args[i].reg && !args[i].real && reserved + registers.size() < 3))
            registers.push_back(i);
        else order.push_back(i);
    }
    // Evaluate stack arguments in source order and register arguments by
    // decreasing demand. Break ties in reverse argument order.
    std::sort(registers.begin(), registers.end(), [&](usize i, usize j) {
        auto a = args[i].demand.score, b = args[j].demand.score;
        return a == b ? i > j : a > b;
    });
    for (usize i : registers) order.push_back(i);
    return order;
}

inline unsigned extra_integer(unsigned v) { return v | ((v + 64) & 0x3c0); }

inline Demand call_demand(const Vec<Argument>& args, unsigned reserved = 0,
                          bool cdecl = false, unsigned indirect = 0, bool bound = false) {
    unsigned n = reserved;
    u16 score = 0x1c03;
    for (const auto& arg : args) {
        score |= arg.demand.score | (arg.real ? 0xcc : 0x44);
        if (!arg.real) ++n;
    }
    if (reserved) score |= 0x44;
    if (indirect) score |= indirect;
    if (!cdecl) score |= (64u << (min(n, 3u) + (indirect != 0))) - 64u;
    if (indirect) {
        score = extra_integer(score);
        if (bound) score = extra_integer(score);
    }
    return {score};
}

inline bool left_first(StringView op, Demand a, Demand b, bool real = false, bool wide = false) {
    if (real) {
        if ((a.score | b.score) < 0x1c03) {
            a.score &= 3;
            b.score &= 3;
        }
        if (a.score == b.score) return a.extended || !b.extended;
    } else if (wide) {
        if (op == "*" || op == "div" || op == "mod") return false;
        if (op == "-") return true;
        if (op == "shl" || op == "shr") return !(b.score & 0xc00);
    }
    // A call on the left clobbers the register holding a variable count.
    if ((op == "shl" || op == "shr") && (a.score & 0x1000)) return true;
    if (op == "shl" || op == "shr" || op == "[]" || op == ":=") return a.score > b.score;
    return a.score >= b.score;
}

inline Demand binary_demand(StringView op, Demand a, Demand b, bool real = false, bool wide = false) {
    unsigned l = a.score, r = b.score;
    bool compare = op == "=" || op == "<>" || op == ">" || op == "<" || op == ">=" || op == "<=";
    bool shift = op == "shl" || op == "shr";
    bool divide = op == "div" || op == "mod";
    if (real && !compare) {
        if (op == "*" || op == "/") {
            if (!a.constant) l |= 0x41;
            if (!b.constant) r |= 0x41;
        }
        return {u16(l | r | ((r + 1) & 3)), true};
    }
    if (wide) {
        if (op == "*" || divide || shift) return {u16(l | r | 0x1c03)};
        return {u16(l | r | 0xc00 | (a.constant || b.constant ? 0 : 0x40))};
    }
    if (compare) return {u16(l | r | 0x444 | (((l & r) + 1) & 3))};
    if (shift) return {u16(l | extra_integer(r) | (b.constant ? 0 : 0x10c0))};
    if (divide) return {u16(l | extra_integer(r) | 0xc00)};
    if (op == "[]") return {u16(l | r | 0x40 | (b.constant ? 0 : extra_integer(l & r)))};
    return {u16(l | r | extra_integer(min(l, r)) | (op == "-" && l < r ? 0xc0 : 0))};
}

struct IntType {
    u8 bytes = 4;
    bool uns = false;
    bool constant = false;
    bool explicit_cast = false;
    bool nonnegative = false;
    i64 value = 0;

    bool exact_range() const { return constant && !explicit_cast; }
};

inline IntType integer_result(StringView op, IntType a, IntType b, bool integer32) {
    if (op == "shl" || op == "shr")
        return {u8(max<int>(a.bytes, 4)), a.uns};
    if (op == "and" && a.uns != b.uns) {
        // A mask must preserve every bit of the unsigned operand. With a
        // narrow mask FPC uses the next signed type, then Cardinal or QWord.
        u8 mask = a.uns ? a.bytes : b.bytes;
        if (mask >= (a.uns ? b.bytes : a.bytes)) {
            if (mask >= 4) return {mask, true};
            if (!integer32) return {u8(2 * mask), false};
        }
    }
    if (a.bytes == 8 || b.bytes == 8) {
        bool signed64 = (a.bytes == 8 && !a.uns) || (b.bytes == 8 && !b.uns);
        // For div and mod, signed operands narrower than Int64 also force
        // signed arithmetic unless they're nonnegative constants.
        auto negative = [](IntType x) { return !x.uns && !(x.constant && x.value >= 0); };
        if (op == "div" || op == "mod") signed64 |= negative(a) || negative(b);
        return {8, !signed64};
    }
    if (!integer32) {
        if (op == "and" || ((op == "or" || op == "xor") && a.uns == b.uns))
            return {u8(max<int>(a.bytes, b.bytes)), a.uns && b.uns};
        return {8, a.uns && b.uns && op != "-"};
    }

    // A Byte sum selects the Integer overload even when scaling the sum
    // requires an unsigned 32-bit result.
    auto high = [](IntType x) -> i64 {
        if (x.exact_range()) return x.value;
        return (i64{1} << (x.bytes * 8 - !x.uns)) - 1;
    };
    auto positive = [](IntType x) { return x.exact_range() ? x.value >= 0 : x.uns || x.nonnegative; };
    bool both = positive(a) && positive(b);
    i64 x = high(a), y = high(b);
    if (x > 2147483647 || y > 2147483647) return {u8(both ? 4 : 8), both};
    bool nonnegative = both && op != "-" && !(a.constant && b.constant);
    if (nonnegative && ((op == "+" && x + y > 2147483647) || (op == "*" && x * y > 2147483647)))
        return {4, true};
    return {4, false, false, false, nonnegative};
}

// A Pascal real literal can distinguish adjacent binary80 values even when
// the eventual storage is only Double. Split it only at code generation.
inline X87Bits real_literal(StringView text) {
    bool neg = text.starts_with('-');
    if (neg || text.starts_with('+')) text.remove_prefix(1);
    SfBits bits;
    if (!sf_from_text(text, sf_formats[0], &bits)) fatal("invalid Pascal real literal '{}'", text);
    return {bits.lo, u16(bits.hi | (neg ? 0x8000 : 0))};
}

inline Code real_code(X87Bits v, bool single = false) {
    double d = x87_to_f64(v);
    Level level = std::signbit(d) ? Level::Unary : Level::Primary;
    if (std::isnan(d)) return single ? cpp::compute("__builtin_nanf", {"\"\""}) : cpp::compute("__builtin_nan", {"\"\""});
    if (std::isinf(d)) return cpp::text(String(d < 0 ? "-" : "") + (single ? "__builtin_huge_valf()" : "__builtin_huge_val()"), level);
    // Use hexadecimal unless a short decimal has the same value.
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.9g", d);
    if (std::strtod(buf, nullptr) != d) std::snprintf(buf, sizeof buf, "%a", d);
    String text = buf;
    if (text.find_first_of(".ep") == String::npos) text += ".0";
    return cpp::text(single ? text + "f" : text, level);
}

inline X87Bits real_residual(X87Bits v, double high) {
    X87Bits tail;
    if (std::isfinite(high)) x87_fold('-', v, x87_from_double(high), &tail);
    return tail;
}

} // namespace Ftl::Pascal
