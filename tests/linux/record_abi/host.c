#include "api.h"

// SysV ignores the tail padding for both the argument and the result.
Padded host_padded(Padded p) { return (Padded){p.d + 1}; }
unsigned char host_inc(unsigned char x) { return x + 1; }
short host_short(short x) { return x + 1; }
int host_narrow(int (*cb)(signed char), unsigned x) { return cb(x); }

Mixed host_mix(Mixed m, Tiny t) {
    return (Mixed){m.x + t.v[0], m.y + t.v[1] + t.v[2]};
}

Point host_point(Point p, Mixed m) {
    return (Point){p.x + m.x, p.y + m.y};
}

Large host_call(Callback f, Large a, Point p, Mixed m) {
    return f(a, p, m);
}

// Only one GP register remains for the pair on SysV x86-64. The pair
// goes entirely on the stack, so the register belongs to the next long.
long host_spill(long a, long b, long c, long d, long e, Pair p, long f, Tiny t) {
    return a + b + c + d + e + p.a + 2*p.b + 3*f + t.v[2];
}

// AAPCS64 skips x1 for the aligned pair and spills the whole Vec3.
// The three floats are contiguous, followed by padding before the tail.
int host_align(long n, Aligned p, long m, double a, double b, double c, double d,
               double e, double f, Vec3 v, float tail) {
    return n == 1 && p.a == 2 && p.b == 3 && m == 4 && f == 10 &&
           v.x == 11 && v.y == 12 && v.z == 13 && tail == 14;
}
