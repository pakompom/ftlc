#include <arm_neon.h>
#include <string.h>

_Static_assert(sizeof(float32x2_t) == 8 && sizeof(uint8x8_t) == 8, "D register width");
_Static_assert(_Alignof(uint64x1_t) == 8, "D register alignment");

__attribute__((noinline)) void clear(uint64_t *p) {
    p[0] = p[1] = 0;
}

// Both halves must survive a call that overwrites the original values.
// A D register holds *bits*, even if they look like a signalling NaN.
__attribute__((noinline)) void swap_halves(uint64_t *p, uint64_t *out) {
    uint64x2_t pair = vld1q_u64(p);
    uint64x1_t lo = vget_low_u64(pair), hi = vget_high_u64(pair);
    clear(p);
    vst1q_u64(out, vcombine_u64(hi, lo));
    vst1q_u64(out + 2, vcombine_u64(lo, hi));
}

int main(int argc, char **argv) {
    uint64_t bits[2] = {0x7ff0000000000000ULL + argc, 0xfff8123456789abcULL};
    uint64_t a = bits[0], b = bits[1], out[4];
    swap_halves(bits, out);
    if (out[0] != b || out[1] != a || out[2] != a || out[3] != b) return 1;

    uint8_t x[8] = {0, 1, 4, 255, 128, 127, 254, 36};
    uint8_t y[26] = {42};
    y[25] = 99;
    uint16x8_t w = vmovl_u8(vld1_u8(x)), sum = vaddq_u16(w, w);
    int16x8_t delta = vsubq_s16(vreinterpretq_s16_u16(w), vdupq_n_s16(4));
    vst1_u8(y + 17, vqmovun_s16(delta));
    vst1_u8(y + 9, vqmovn_u16(sum));
    vst1_u8(y + 1, vmovn_u16(sum));
    if (y[0] != 42 || y[25] != 99) return 2;
    for (int i = 0; i < 8; ++i) {
        if (y[1 + i] != (uint8_t)(2 * x[i])) return 3;
        if (y[9 + i] != (x[i] >= 128 ? 255 : 2 * x[i])) return 4;
        if (y[17 + i] != (x[i] < 4 ? 0 : x[i] - 4)) return 5;
    }

    // Neither entering a vector function nor extracting a half performs
    // floating-point arithmetic. Converting through double would set the
    // quiet bit in the first signaling NaN.
    unsigned raw[4] = {0xff800000u + argc, 0x80000000u, 42, 0x7f800123u};
    float data[4];
    memcpy(data, raw, sizeof data);
    float32x4_t v = vld1q_f32(data);
    unsigned moved[4];
    vst1q_u32(moved, vreinterpretq_u32_f32(vcombine_f32(vget_high_f32(v), vget_low_f32(v))));
    for (int i = 0; i < 4; ++i)
        if (moved[i] != raw[i ^ 2]) return 6;

    // ADDP halves come from different inputs, with wrapping at each lane.
    uint8x16_t pairs = vpaddq_u8(vcombine_u8(vld1_u8(x), vld1_u8(x)),
                                 vreinterpretq_u8_u16(vmovq_n_u16(0xff01 + argc)));
    if (vgetq_lane_u8(pairs, 1) != 3) return 7;
    if (vget_lane_u64(vreinterpret_u64_u8(vget_high_u8(pairs)), 0) != 0x0101010101010101ULL) return 8;
    return 0;
}
