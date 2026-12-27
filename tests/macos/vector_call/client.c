#include "calls.h"

static Vec transform(float32x4_t v, float32x2_t u, float a, float b, float c,
                     float d, float e, float f, float g, Mask m, int k) {
    float data[4];
    vst1q_f32(data, vaddq_f32(v, vcombine_f32(u, u)));
    Vec r = {data[0] + a + 2*b + m[0], data[1] + c + 2*d + m[1],
             data[2] + e + 2*f + m[2], data[3] + g + k + m[3]};
    return r;
}

int main(void) {
    float data[4] = {10, 20, 30, 40};
    Mask m = {1, 2, 3, 4};
    Vec r = roundtrip(transform, vld1q_f32(data), vld1_f32(data), 1, 2, 3, 4, 5, 6, 7, m, 8);
    if (r.x != 51 || r.y != 46 || r.z != 61 || r.w != 72) return 1;
    float32x2_t hi = upper(r);
    if (vget_lane_f32(hi, 0) != r.z || vget_lane_f32(hi, 1) != r.w) return 2;
    Row row = {vld1q_f32(data)};
    Halves h = {vld1_f32(data), vld1_f32(data + 2)};
    double values[] = {1, 2, 3, 4};
    float64x2x2_t pair = {{vld1q_f64(values), vld1q_f64(values + 2)}};
    float32x4x4_t x;
    for (int i = 0; i < 4; ++i) x.val[i] = vdupq_n_f32(i);
    x = rows(row, h, pair, x, 5);
    float result[16];
    vst4q_f32(result, x);
    for (int i = 0; i < 4; ++i) {
        float *p = result + i * 4;
        if (p[0] != data[i] || p[1] != data[i ^ 2] + 1 || p[2] != values[i] + 2 || p[3] != 8) return 3;
    }
    // Darwin takes a one-float vector in w0 but returns it in s0.
    Single one = {2.5f};
    if (shift(one, 3)[0] != 5.5f) return 4;
    // Four doubles in a vector travel by address, unlike a four-double HFA.
    Block block = {1, {10, 20, 30, 40}};
    Wide input = {1, 2, 3, 4};
    Wide output = update(input, &block);
    if (input[1] != 2 || output[0] != 1 || output[1] != 32 || output[2] != 3 || output[3] != 4) return 5;
    return 0;
}
