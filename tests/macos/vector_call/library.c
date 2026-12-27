#include "calls.h"

Vec roundtrip(Transform fn, float32x4_t v, float32x2_t u, float a, float b, float c,
              float d, float e, float f, float g, Mask m, int k) {
    return fn(vrev64q_f32(v), u, g, f, e, d, c, b, a, m + 1, k * 2);
}

float32x2_t upper(Vec v) { return v.zw; }

Single shift(Single x, int n) { return x + (float)n; }

Wide update(Wide x, const Block *p) {
    x[p->tag] += p->data[2];
    return x;
}

float32x4x4_t rows(Row r, Halves h, float64x2x2_t d, float32x4x4_t x, float tail) {
    x.val[0] += r.v;
    x.val[1] += vcombine_f32(h.b, h.a);
    x.val[2] += vcombine_f32(vcvt_f32_f64(d.val[0]), vcvt_f32_f64(d.val[1]));
    x.val[3] += tail;
    return x;
}
