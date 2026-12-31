#include <bit>
#include <cmath>
#include <compare>
#include <cstdint>
#include <ctime>
#include <limits>
#include <type_traits>

[[noreturn]] void ps_int_overflow();
[[noreturn]] void ps_div_zero();
[[noreturn]] void ps_range_error();

// Compare before narrowing. One signed extra bit accommodates the whole
// Pascal signed/unsigned 64-bit domain, including negative array bounds.
template<class N> inline __int128 ps_ordinal(N x) { return x; }
inline __int128 ps_ordinal(char x) { return (unsigned char)x; }
template<class T, class N> inline T ps_checked_cast(N value, __int128 low, __int128 high) {
    __int128 x = ps_ordinal(value);
    if (x < low || x > high) ps_range_error();
    return T(x);
}

template<class N> inline intptr_t ps_checked_index(N value, __int128 low, __int128 high) {
    __int128 x = ps_checked_cast<__int128>(value, low, high);
    return intptr_t(x - low);
}

template<class A, class N> inline intptr_t ps_element_index(const A& a, N i, __int128 low) {
    return ps_checked_index(i, low, low + a.size() - 1);
}

// A ShortString exposes its length byte at index zero. The accessible
// buffer is determined by its declared capacity.
template<int Capacity, class N>
inline intptr_t ps_element_index(const PsShort<Capacity>&, N i, __int128) {
    return ps_checked_index(i, 0, Capacity) - 1;
}

template<class A, class N> inline decltype(auto) ps_checked_at(A&& a, N i, __int128 low) {
    return a[ps_element_index(a, i, low)];
}
template<class A, class N> inline decltype(auto) ps_checked_write(A& a, N i, __int128 low) {
    return a.write(ps_element_index(a, i, low));
}

template<class T> inline T ps_checked_add(T x, T y) {
    T r;
    if (__builtin_add_overflow(x, y, &r)) ps_int_overflow();
    return r;
}
template<class T> inline T ps_checked_sub(T x, T y) {
    T r;
    if (__builtin_sub_overflow(x, y, &r)) ps_int_overflow();
    return r;
}
template<class T> inline T ps_checked_abs(T x) { return x < 0 ? ps_checked_sub<T>(0, x) : x; }
template<class T, class N> inline void ps_checked_step(T& x, N by, bool down) {
    T r;
    if (down ? __builtin_sub_overflow(x, by, &r) : __builtin_add_overflow(x, by, &r)) ps_int_overflow();
    x = r;
}
template<class T> inline T ps_checked_mul(T x, T y) {
    T r;
    if (__builtin_mul_overflow(x, y, &r)) ps_int_overflow();
    return r;
}

// Both booleans are known at the use site, even in large routines where
// the regular inliner stops considering calls.
template<class T> [[gnu::always_inline]] inline T ps_divmod(T x, T y, bool remainder, bool checked) {
    if (!y) ps_div_zero();
    if constexpr (std::numeric_limits<T>::is_signed) {
        if (x == std::numeric_limits<T>::min() && y == -1) {
            if (checked) ps_int_overflow();
            ps_div_zero();
        }
    }
    return remainder ? x % y : x / y;
}

// FPC returns $FF for a zero operand at every width.
inline unsigned ps_bit_scan(std::uint64_t x, bool reverse) {
    if (!x) return 255;
    return reverse ? std::bit_width(x) - 1 : std::countr_zero(x);
}

// Currency uses a 64-bit integer scaled by 10,000. Round exact products to nearest even.
struct PsCurrency {
    std::int64_t value;
    PsCurrency() = default;
    static constexpr PsCurrency raw(std::int64_t n) { PsCurrency c{}; c.value = n; return c; }
    template<class T> requires std::is_arithmetic_v<T> explicit PsCurrency(T x) {
        if constexpr (std::is_integral_v<T>) value = std::int64_t(std::uint64_t(x) * 10000);
        else value = scale(x);
    }
    static std::int64_t scale(double x) {
        x = std::nearbyint(x * 10000);
        return x >= 0x1p63 ? INT64_MAX : x < -0x1p63 ? INT64_MIN : std::int64_t(x);
    }
    template<class T> requires std::is_arithmetic_v<T> explicit operator T() const {
        if constexpr (std::is_integral_v<T>) return T(value / 10000);
        else return T(double(value) / 10000);
    }
    // Undo the second scale factor of a product, ties to even.
    static __int128 unscale(__int128 n) {
        __int128 whole = n / 10000;
        int rest = int(n % 10000);
        if (rest < 0) rest = -rest;
        if (rest > 5000 || (rest == 5000 && (whole & 1))) whole += n < 0 ? -1 : 1;
        return whole;
    }
    PsCurrency operator-() const { return raw(-value); }
    PsCurrency operator+(PsCurrency x) const { return raw(value + x.value); }
    PsCurrency operator-(PsCurrency x) const { return raw(value - x.value); }
    PsCurrency operator*(std::int64_t n) const { return raw(std::int64_t(std::uint64_t(value) * std::uint64_t(n))); }
    PsCurrency operator*(PsCurrency x) const { return raw(std::int64_t(unscale(__int128(value) * x.value))); }
    // Truncate the quotient before rescaling.
    PsCurrency operator/(PsCurrency x) const {
        if (!x.value) ps_div_zero();
        return raw(value / x.value * 10000);
    }
    PsCurrency operator%(PsCurrency x) const {
        if (!x.value) ps_div_zero();
        return raw(value % x.value);
    }
    auto operator<=>(const PsCurrency& x) const = default;
};
// Either factor can be an unscaled integer.
template<char Op, class A, class B> PsCurrency ps_currency_checked(A a, B b) {
    __int128 x, y;
    if constexpr (std::is_integral_v<A>) x = a; else x = a.value;
    if constexpr (std::is_integral_v<B>) y = b; else y = b.value;
    __int128 n = Op == '+' ? x + y : Op == '-' ? x - y : x * y;
    if (Op == '*' && std::is_same_v<A, B>) n = PsCurrency::unscale(n);
    if (n != std::int64_t(n)) ps_int_overflow();
    return PsCurrency::raw(std::int64_t(n));
}
inline PsCurrency ps_abs(PsCurrency x) { return x.value < 0 ? -x : x; }
inline PsCurrency ps_sqr(PsCurrency x) { return x * x; }
inline PsCurrency ps_int(PsCurrency x) { return PsCurrency::raw(x.value / 10000 * 10000); }
inline PsCurrency ps_frac(PsCurrency x) { return PsCurrency::raw(x.value % 10000); }
inline std::int64_t ps_trunc(PsCurrency x) { return x.value / 10000; }
inline std::int64_t ps_round(PsCurrency x) { return std::int64_t(PsCurrency::unscale(x.value)); }

template<class T> inline T ps_popcount(T x) { return T(__builtin_popcountll(x)); }

template<class T> inline T ps_sqr(T a) { return a * a; }
inline double ps_frac(double x) { return x - std::trunc(x); }

inline std::int64_t ps_trunc(double x) {
    if (!(x >= -0x1p63 && x < 0x1p63)) return (-9223372036854775807LL - 1);
    return static_cast<std::int64_t>(x);
}

inline std::int64_t ps_round(double x) {
    // Delphi Round uses nearest-even at the default precision setting.
    return ps_trunc(std::nearbyint(x));
}

// For binary32 rounding, the binary64 result suffices except at midpoints.
// Use the sign of the exact residual to break those ties.
inline bool ps_pc_midpoint(double x) {
    auto bits = std::bit_cast<std::uint64_t>(x);
    unsigned exponent = (bits >> 52) & 2047;
    if (exponent < 873 || exponent > 1150) return false;
    // Binary32 has fixed spacing below its smallest normal value.
    unsigned drop = exponent < 897 ? 926 - exponent : 29;
    auto half = 1ULL << (drop - 1);
    return (bits & (2 * half - 1)) == half;
}

inline float ps_pc_adjust(double x, double residual) {
    auto bits = std::bit_cast<std::uint64_t>(x);
    if (residual != 0) bits += (x > 0) == (residual > 0) ? 1 : -1;
    return float(std::bit_cast<double>(bits));
}

inline double ps_pc_sum_error(double a, double b, double sum) {
    double right = sum - a;
    return (a - (sum - right)) + (b - right);
}

// Return 2 for unordered. Greater-than predicates swap their operands so
// the generated comparison with zero is false for unordered values too.
inline int ps_pc_cmp(double a, double b, double al, double bl) {
    if (a == b) return (al > bl) - (al < bl);
    return a < b ? -1 : a > b ? 1 : 2;
}

inline float ps_pc_add(double a, double b, double al, double bl) {
    double sum = a + b;
    if (al == 0 && bl == 0) {
        if (!ps_pc_midpoint(sum)) return float(sum);
        return ps_pc_adjust(sum, ps_pc_sum_error(a, b, sum));
    }
    double tail = al + bl;
    double x = sum + tail;
    if (!ps_pc_midpoint(x)) return float(x);
    return ps_pc_adjust(x, ps_pc_sum_error(a, b, sum) + ps_pc_sum_error(sum, tail, x));
}

inline float ps_pc_sub(double a, double b, double al, double bl) {
    return ps_pc_add(a, -b, -al, -bl);
}

// A low part of a binary80 literal can move the leading result across
// a nearby midpoint. Consider its two neighbors when testing for a tie.
inline double ps_pc_candidate(double x) {
    return std::bit_cast<double>((std::bit_cast<std::uint64_t>(x) + 2) & ~3ULL);
}

inline float ps_pc_mul_slow(double a, double b, double al, double bl) {
    double product = a * b;
    double x = al == 0 && bl == 0 ? product : ps_pc_candidate(product);
    if (!ps_pc_midpoint(x)) return float(product);
    double error = std::fma(a, b, -x);
    if (bl != 0) error = std::fma(a, bl, error);
    if (al != 0) error = std::fma(al, b, error) + al * bl;
    return ps_pc_adjust(x, error);
}

inline float ps_pc_div(double a, double b, double al, double bl) {
    double quotient = a / b;
    double x = al == 0 && bl == 0 ? quotient : ps_pc_candidate(quotient);
    if (!ps_pc_midpoint(x)) return float(quotient);
    // Keep the residual representable even for subnormal numerators.
    if (std::fabs(a) < 0x1p-820) {
        a *= 0x1p128;
        b *= 0x1p128;
        al *= 0x1p128;
        bl *= 0x1p128;
    }
    double error = std::fma(-x, b, a) + al - x * bl;
    return ps_pc_adjust(x, b < 0 ? -error : error);
}

// Two Single operands can be rounded directly by the hardware. Require the
// same type on both sides so wider operands are never rounded before the op.
template<class F> requires std::is_same_v<F,float> inline float ps_pc_add(F a, F b) { return a + b; }
template<class F> requires std::is_same_v<F,float> inline float ps_pc_sub(F a, F b) { return a - b; }
template<class F> requires std::is_same_v<F,float> inline float ps_pc_mul(F a, F b) { return a * b; }
template<class F> requires std::is_same_v<F,float> inline float ps_pc_div(F a, F b) { return a / b; }
template<class F> requires std::is_same_v<F,float> inline float ps_pc_sqr(F a) { return a * a; }
template<class F> requires std::is_same_v<F,float> inline float ps_pc_sqrt(F a) { return std::sqrt(a); }

// Keep the common two-operand path small enough to inline. A normal Single
// drops 29 significand bits, so only 100...0 needs the exact tie check.
// Results below the smallest normal Single use the full exponent test.
inline bool ps_pc_quick(double x) {
    auto bits = std::bit_cast<std::uint64_t>(x);
    return (bits & 0x1fffffff) != 0x10000000 && (bits << 1) >= (897ULL << 53);
}
inline float ps_pc_add(double a, double b) {
    double x = a + b;
    return ps_pc_quick(x) ? float(x) : ps_pc_add(a, b, 0, 0);
}
inline float ps_pc_sub(double a, double b) { return ps_pc_add(a, -b); }
inline float ps_pc_mul(double a, double b) {
    double x = a * b;
    return ps_pc_quick(x) ? float(x) : ps_pc_mul_slow(a, b, 0, 0);
}
inline float ps_pc_mul(double a, double b, double al, double bl) {
    double x = a * b;
    // A split literal can change a product near a tie. Check the same
    // neighborhood as the full precision path before returning early.
    return ps_pc_quick(ps_pc_candidate(x)) ? float(x) : ps_pc_mul_slow(a, b, al, bl);
}
inline float ps_pc_div(double a, double b) {
    double x = a / b;
    return ps_pc_quick(x) ? float(x) : ps_pc_div(a, b, 0, 0);
}

inline float ps_pc_sqr(double a) { return ps_pc_mul(a, a); }
inline float ps_pc_sqrt(double a) {
    double x = std::sqrt(a);
    if (!ps_pc_midpoint(x)) return float(x);
    return ps_pc_adjust(x, std::fma(-x, x, a));
}

// PC24COMPACT uses inline linkage to share definitions across objects
// and noinline to keep wide operations out of callers. Single operands
// still use hardware arithmetic.
#define PS_PC_SHARED_BINARY(op) \
    template<class F> requires std::is_same_v<F,float> \
    inline float ps_pc_shared_##op(F a, F b) { return ps_pc_##op(a, b); } \
    [[gnu::noinline]] inline float ps_pc_shared_##op(double a, double b) { return ps_pc_##op(a, b); } \
    [[gnu::noinline]] inline float ps_pc_shared_##op(double a, double b, double al, double bl) { \
        return ps_pc_##op(a, b, al, bl); \
    }
PS_PC_SHARED_BINARY(add)
PS_PC_SHARED_BINARY(sub)
PS_PC_SHARED_BINARY(mul)
PS_PC_SHARED_BINARY(div)
#undef PS_PC_SHARED_BINARY
template<class F> requires std::is_same_v<F,float> inline float ps_pc_shared_sqr(F a) { return ps_pc_sqr(a); }
template<class F> requires std::is_same_v<F,float> inline float ps_pc_shared_sqrt(F a) { return ps_pc_sqrt(a); }
[[gnu::noinline]] inline float ps_pc_shared_sqr(double a) { return ps_pc_sqr(a); }
[[gnu::noinline]] inline float ps_pc_shared_sqrt(double a) { return ps_pc_sqrt(a); }

inline float ps_pc_frac(double a) { return ps_pc_sub(a, std::trunc(a)); }

// The inverse trig functions round their algebraic steps separately.
// atan2 itself uses both unrounded arguments and preserves signed zero.
inline double ps_pc_acos(double x) {
    double radicand = ps_pc_mul(ps_pc_sub(1.0, x), ps_pc_add(1.0, x));
    return std::atan2(double(ps_pc_sqrt(radicand)), x);
}
inline double ps_pc_asin(double x) {
    double radicand = ps_pc_sub(1.0, ps_pc_sqr(x));
    return std::atan2(x, double(ps_pc_sqrt(radicand)));
}
inline float ps_pc_acos_single(float x) { return float(ps_pc_acos(x)); }
inline float ps_pc_asin_single(float x) { return float(ps_pc_asin(x)); }
inline float ps_math_acos_single(float x) { return std::acos(x); }
inline float ps_math_asin_single(float x) { return std::asin(x); }

inline double ps_pc_exp(double x, double lo = 0) {
    // The multiplier is log2(e) rounded to a 64-bit significand. Round
    // the reduction and the reconstructed significand separately. Scaling
    // must preserve the exponent range of the destination Double.
    if (!std::isfinite(x)) return x - x;
    if (x > 1024) return __builtin_huge_val();
    if (x < -1024) return 0;
    double y = ps_pc_mul(x, 1.4426950408889634, lo, 2.0383000842727483e-17);
    int n = int(ps_round(y));
    float fraction = float(std::exp2(y - n));
    return std::ldexp(double(fraction), n);
}

inline double ps_pc_intpower(double base, int exponent) {
    // Delphi takes the reciprocal *after* the rounded multiplies.
    unsigned count = exponent < 0 ? 0u - unsigned(exponent) : unsigned(exponent);
    double value = 1;
    while (count) {
        if (count & 1) value = ps_pc_mul(value, base);
        count >>= 1;
        if (count) base = ps_pc_sqr(base);
    }
    return exponent < 0 ? ps_pc_div(1, value) : value;
}

inline double ps_pc_power(double base, double exponent) {
    if (std::fabs(exponent) <= 2147483647 && exponent == std::trunc(exponent))
        return ps_pc_intpower(base, int(exponent));
    if (base == 0 || std::isnan(base)) return base;
    return ps_pc_exp(ps_pc_mul(exponent, std::log(base)));
}

inline double ps_math_intpower(double base, int exponent) {
    unsigned count = unsigned(exponent);
    if (exponent < 0) {
        base = 1 / base;
        count = 0u - count;
    }
    double value = 1;
    while (count) {
        if (count & 1) value *= base;
        count >>= 1;
        if (count) base *= base;
    }
    return value;
}

inline double ps_math_power(double base, double exponent) {
    if (std::fabs(exponent) <= 2147483647 && exponent == std::trunc(exponent))
        return ps_math_intpower(base, int(exponent));
    return std::pow(base, exponent);
}

inline double ps_math_roundto(double x, int digits) {
    // Scale by a positive power to avoid rounding a decimal fraction first.
    if (digits < -308) return x;
    double scale = ps_math_intpower(10, digits < 0 ? -digits : digits);
    double units = digits < 0 ? x * scale : x / scale;
    if (!(std::fabs(units) < 0x1p52)) return x;
    double rounded = std::nearbyint(units);
    return digits < 0 ? rounded / scale : rounded * scale;
}

inline double ps_pc_roundto(double x, int digits) {
    // PC24 rounds the decimal step, the quotient and the product separately.
    double step = ps_pc_intpower(10, digits);
    double units = ps_pc_div(x, step);
    if (!(std::fabs(units) < 0x1p52)) return x;
    return ps_pc_mul(std::nearbyint(units), step);
}

#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern std::uint32_t ps_randseed;
#else
std::uint32_t ps_randseed = 0;
#endif

inline void ps_randomize() {
    // The Unix RTL uses seconds since the epoch, including on Darwin.
    ps_randseed = std::uint32_t(std::time(nullptr));
}

inline std::uint32_t ps_next_random() {
    ps_randseed = ps_randseed * 134775813u + 1;
    return ps_randseed;
}

inline double ps_random() { return float(double(ps_next_random()) * 0x1p-32); }
inline std::int32_t ps_random(std::int32_t limit) {
    return std::int32_t((std::uint64_t(ps_next_random()) * std::uint32_t(limit)) >> 32);
}
