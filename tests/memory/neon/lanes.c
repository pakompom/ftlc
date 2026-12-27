#include <arm_neon.h>
__attribute__((noinline)) int adjust(uint8_t *p, int k) {
    uint8x16_t a = vld1q_u8(p);
    uint8x16_t b = vaddq_u8(a, vdupq_n_u8(k));
    vst1q_u8(p, b);
    uint8x16_t mask = vceqq_u8(b, vdupq_n_u8(0));
    return vaddlvq_u8(b) == 2047 && vaddvq_u8(b) == 255 &&
           vaddlvq_u8(vcntq_u8(mask)) == 8 && vgetq_lane_u8(a, 15) == 254;
}
int main(int argc, char **argv) {
    uint8_t bytes[18] = {77, 255, 254, 0, 254, 0, 254, 0, 254, 0, 254, 0, 254, 0, 254, 0, 254, 88};
    int k = argc;
    if (!adjust(bytes + 1, k) || bytes[0] != 77 || bytes[1] || bytes[16] != 255 || bytes[17] != 88) return 1;
    int16x8_t s = vmulq_s16(vdupq_n_s16(-300), vdupq_n_s16(k + 1));
    if (vaddlvq_s16(s) != -4800) return 2;
    uint64x2_t t = vdupq_n_u64((1ul << 40) + k);
    if (vaddvq_u64(t) != (2ul << 40) + 2) return 3;
    float x[4] = {2, 4, 6, 8};
    vst1q_f32(x, vmulq_f32(vld1q_f32(x), vdupq_n_f32(0.5f * k)));
    double y[2] = {3, 5};
    vst1q_f64(y, vaddq_f64(vld1q_f64(y), vdupq_n_f64(k)));
    return x[0] != 1 || x[3] != 4 || y[0] != 4 || y[1] != 6;
}
