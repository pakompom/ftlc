#include "calls.h"

Vec roundtrip(Transform fn, float32x4_t v, float32x2_t u, float a, float b, float c,
              float d, float e, float f, float g, Mask m, int k) {
    return fn(vrev64q_f32(v), u, g, f, e, d, c, b, a, m + 1, k * 2);
}

float32x2_t upper(Vec v) { return v.zw; }
