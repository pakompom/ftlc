#include <arm_neon.h>

// All 24 vectors are live before the first store, and the input aliases
// the output. Reversing groups exercises spilled tuple elements.
__attribute__((noinline)) void shuffle(float *dst, const float *src) {
#define GROUPS(F) F(0) F(1) F(2) F(3) F(4) F(5)
#define LOAD(k) float32x4x4_t a##k = vld4q_f32(src + 16 * k);
    GROUPS(LOAD)
#define STORE(k) vst4q_f32(dst + 16 * (5 - k), a##k);
    GROUPS(STORE)
}

__attribute__((noinline)) void blend(float *dst, const float *src) {
    float32x4x3_t c = vld3q_f32(src);
    c.val[1] = vaddq_f32(c.val[1], c.val[2]);
    vst3q_f32(dst, c);
}

// The member starts at a nonzero offset. Copies of the tuple must still
// meet the packed vector accesses inside the local record.
__attribute__((noinline)) void accumulate(float32x4x2_t *dst, const float32x4x2_t *src) {
    struct { int tag; float32x4x2_t pair; } box;
    box.pair = *src;
    box.pair.val[1] = vaddq_f32(box.pair.val[1], box.pair.val[0]);
    *dst = box.pair;
}

int main(int argc, char **argv) {
    float data[97];
    for (int i = 0; i < 97; ++i) data[i] = i + argc;
    blend(data + 1, data + 1);
    for (int i = 0; i < 12; ++i)
        if (data[i + 1] != i + 2 + (i % 3 == 1 ? i + 3 : 0)) return 1;
    float32x4x2_t t = vld2q_f32(data + 13);
    t.val[0] = t.val[1];
    vst2q_f32(data, t);
    for (int i = 0; i < 8; ++i)
        if (data[i] != 15 + i / 2 * 2) return 2;
    accumulate(&t, &t);
    vst2q_f32(data, t);
    for (int i = 0; i < 8; ++i)
        if (data[i] != (15 + i / 2 * 2) * (1 + i % 2)) return 5;
    for (int i = 0; i < 97; ++i) data[i] = i + argc;
    shuffle(data + 1, data + 1);
    for (int i = 0; i < 96; ++i)
        if (data[i + 1] != 2 + 16 * (5 - i / 16) + i % 16) return 3;

    // Expand interleaved RGB bytes to RGBA without changing the order.
    uint8_t rgb[48], rgba[64];
    for (int i = 0; i < 48; ++i) rgb[i] = i + argc;
    uint8x16x3_t s = vld3q_u8(rgb);
    uint8x16x4_t d = {{s.val[0], s.val[1], s.val[2], vdupq_n_u8(255)}};
    vst4q_u8(rgba, d);
    for (int i = 0; i < 64; ++i)
        if (rgba[i] != (i % 4 == 3 ? 255 : rgb[3 * (i / 4) + i % 4])) return 4;
    return 0;
}
