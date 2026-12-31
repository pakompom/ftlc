#include <arm_neon.h>
#include <stdio.h>

float weighted_sum(const float *p);

#ifndef LANE
#define LANE (1 + 2)
#endif
#ifndef BYTE_LANE
#define BYTE_LANE 15
#endif
#ifndef HALF_LANE
#define HALF_LANE 3
#endif

int main(int argc, char **argv) {
    // Comparison masks must preserve all bits, including the sign of zero.
    float p[] = {-4, -0.0f, 9, 16};
    float32x4_t a = vld1q_f32(p), b = vabsq_f32(a);
    uint32x4_t nonnegative = vcgeq_f32(a, vdupq_n_f32(0));
    if (vaddvq_u32(nonnegative) != (uint32_t)-3) return 1;
    float32x4_t c = vbslq_f32(nonnegative, a, b);
    if (vgetq_lane_u32(vreinterpretq_u32_f32(c), 1) != 0x80000000u) return 2;
    if (vaddvq_f32(vsqrtq_f32(c)) != 9 || vminvq_f32(a) != -4 || vmaxvq_f32(a) != 16) return 3;
    float32x4_t nan = vreinterpretq_f32_u32(vdupq_n_u32(0x7FC00001u));
    if (vmaxvq_f32(vminnmq_f32(a, nan)) != 16 || vmaxvq_u32(vceqq_f32(nan, nan))) return 4;

    // Rounding the product first would give zero.
    float32x4_t x = vdupq_n_f32(argc + 0x1p-13f), y = vdupq_n_f32(argc - 0x1p-13f);
    if (vgetq_lane_f32(vfmaq_f32(vdupq_n_f32(-1), x, y), 0) != -0x1p-26f) return 5;
    float32x4_t f = vfmsq_laneq_f32(a, vdupq_n_f32(0.5f), a, LANE);
    if (vgetq_lane_f32(f, 2) != 1 || vgetq_lane_f32(f, 0) != -12) return 6;
    float32x4_t scaled = vfmaq_n_f32(b, a, (float)argc);
    scaled = vfmsq_f32(scaled, b, vdupq_laneq_f32(b, 2));
    if (vgetq_lane_f32(scaled, 0) != -36 || vgetq_lane_f32(scaled, 2) != -63) return 16;
    scaled = vfmsq_f32(a, vdupq_n_f32(vgetq_lane_f32(b, 2)), b);
    if (vgetq_lane_f32(scaled, 0) != -40 || vgetq_lane_f32(scaled, 3) != -128) return 20;

    // Extracting one lane starts on the second float, not the second byte.
    int n = 0;
    float32x4_t e = vextq_f32(vld1q_f32(p + n++), b, 1);
    if (n != 1 || vgetq_lane_f32(e, 1) != 9 || vgetq_lane_f32(e, 3) != 4) return 7;
    e = vsetq_lane_f32(2, e, 2);
    if (vaddvq_f32(vdupq_laneq_f32(e, 2)) != 8 || vaddvq_f32(e) != 15) return 8;
    float32x4_t z = vuzp1q_f32(vzip1q_f32(a, e), vzip2q_f32(a, e));
    if (vminvq_u32(vceqq_f32(z, a)) != 0xffffffffu) return 9;

    double d[] = {-2.25, 4.5};
    float64x2_t h = vld1q_f64(d);
    if (vaddvq_f64(vrndmq_f64(h)) != 1 || vaddvq_f64(vrndnq_f64(h)) != 2) return 10;
    if (vaddvq_f64(vfmaq_laneq_f64(h, h, h, 1)) != 12.375) return 11;
    if (vaddvq_f64(vmulq_f64(h, vdupq_laneq_f64(h, 1))) != 10.125) return 17;
    if (vgetq_lane_s64(vcvtq_s64_f64(h), 0) != -2 || vmaxvq_f64(vcvtq_f64_u64(vcvtq_u64_f64(h))) != 4)
        return 12;

    uint32x4_t bits = vshlq_n_u32(vcvtq_u32_f32(b), 24);
    if (vaddvq_u32(vshrq_n_u32(bits, 24)) != 29 || vmaxvq_u32(vshrq_n_u32(bits, 32))) return 13;
    if (vmaxvq_s32(vshrq_n_s32(vdupq_n_s32(-1), 32)) != -1) return 14;
    uint8x16_t sat = vqaddq_u8(vdupq_n_u8(250), vdupq_n_u8(10));
    uint8_t idx[16] = {15, 16, 255};
    uint8x16_t t = vqtbl1q_u8(sat, vld1q_u8(idx));
    if (vaddlvq_u8(vqsubq_u8(t, vdupq_n_u8(254))) != 14) return 15;
    idx[15] = 201;
    if (vgetq_lane_u8(vld1q_u8(idx), BYTE_LANE) != 201) return 18;
    int16_t small[4] = {1, 2, 3, -argc};
    if (vget_lane_s16(vld1_s16(small), HALF_LANE) != -1) return 19;
    int16_t dst[4] = {4, 5, 6, 7};
    int pos = 1;
    vst1_lane_s16(dst + pos++, vld1_s16(small), HALF_LANE);
    vst1_lane_s16(dst + pos, vld1_s16(small), 0);
    if (pos != 2 || dst[0] != 4 || dst[1] != -1 || dst[2] != 1 || dst[3] != 7) return 21;
    printf("%d", (int)weighted_sum(p));
    return 0;
}
