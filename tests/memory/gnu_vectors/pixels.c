typedef float f4 __attribute__((vector_size(16)));
typedef double d2 __attribute__((vector_size(16)));
typedef int i4 __attribute__((vector_size(16)));
typedef unsigned u4 __attribute__((vector_size(16)));
typedef unsigned long u2 __attribute__((vector_size(16)));
typedef signed char b16 __attribute__((vector_size(16)));

// No NEON include. The same operations should work through the C frontend
// and the C++ operator overloads. Exercise masks across type changes.
__attribute__((noinline)) void pixels(u4 *dst, const f4 *p, const f4 *q, float scale) {
    f4 x = *p, y = *q;
    i4 mask = x * x + y * y <= 4.0f;
    f4 v = __builtin_shufflevector(y, y, 3, 2, 1, 0);
    u4 color = __builtin_convertvector((v * v + 0.125f) * scale, u4);
    *dst = (u4)mask & ((color << 8) | (color >> 2));
}

__attribute__((noinline)) float project(const f4 *x, const f4 *y, float depth) {
    f4 a = *x * *y;
    a[2] = depth;
    f4 p = a + *x;
    return (p[0] + p[1]) + (p[2] + p[3]);
}

// By-value vectors use larger argument slots than the values they hold.
// The byte write truncates and both signed reads must extend to int.
__attribute__((noinline)) i4 patch(i4 v, b16 bytes, int value) {
    bytes[10] = value;
    v[3] = bytes[10] + bytes[13];
    v[1] = v[2];
    return v;
}

__attribute__((noinline)) f4 scale_lane(f4 v, f4 factors) {
    v[1] = factors[2];
    return factors[3] * v;
}

__attribute__((noinline)) f4 reverse_second(f4 a, f4 b) {
    return __builtin_shufflevector(a, b, 7, 6, 5, 4);
}

int main(int argc, char **argv) {
    f4 x = {1, 2, -1, -2}, y = {-1, 2, 0.5f, -0.5f};
    u4 out;
    pixels(&out, &x, &y, argc * 8.0f);
    if (out[0] != 3 * 256 || out[1] || out[2] != 33 * 256 + 8 || out[3]) return 1;

    f4 r = __builtin_shufflevector(x, y, 0, 5, 6, 3);
    f4 s = __builtin_shufflevector(y, x, 2, 3, 4, 5);
    f4 t = __builtin_shufflevector(s, r, 6, 6, 6, 6);
    if (r[0] != 1 || r[1] != 2 || r[2] != 0.5f || r[3] != -2 || s[0] != 0.5f || s[2] != 1 || t[3] != 0.5f) return 2;

    u4 a = {0x80000000u, 32, 63, 12}, b = {31, 2, 3, 0};
    u4 large = (u4)(a > 32u);
    u4 shift = a >> b;
    i4 signed_shift = (i4)a >> 3;
    if (!large[0] || large[1] || !large[2] || large[3] || signed_shift[0] != -268435456) return 3;
    if (shift[0] != 1 || shift[1] != 8 || shift[2] != 7 || shift[3] != 12) return 4;

    d2 z = {1.5, (double)argc};
    d2 w = 3.0 / z + z;
    u2 wide = {1ul << 63, 10};
    u2 back = __builtin_convertvector(__builtin_convertvector(wide, d2) + w, u2);
    if (back[0] != wide[0] || back[1] != 14 || w[0] != 3.5) return 5;

    if (project(&x, &y, argc * 2.0f) != 6) return 6;
    f4 cancellation = {0x1p60f, 1, -0x1p60f, 1}, zero = {0};
    if (project(&cancellation, &zero, 0) != 0) return 7;

    b16 bytes = {0};
    bytes[13] = -9;
    i4 updated = patch((i4)a, bytes, 256 - argc);
    if (updated[3] != -10 || updated[1] != 63 || updated[2] != 63 || (unsigned)updated[0] != a[0]) return 8;
    f4 scaled = scale_lane(x, y);
    if (scaled[0] != -0.5f || scaled[1] != -0.25f || scaled[2] != 0.5f || scaled[3] != 1) return 9;
    f4 reversed = reverse_second(x, y);
    if (reversed[0] != -0.5f || reversed[1] != 0.5f || reversed[2] != 2 || reversed[3] != -1) return 10;

    x[1] = __builtin_nanf("");
    i4 ne = x != y, lt = x < y, ge = x >= y;
    return ne[1] != -1 || lt[1] || ge[1] || lt[2] != -1 || ge[0] != -1;
}
