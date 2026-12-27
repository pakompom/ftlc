#include <arm_neon.h>

// Hold more live vectors than the allocator can keep in registers. Stores
// may alias later inputs, so all values must be loaded before the first one.
#define TRIPLES(F) F(0,1,2) F(3,4,5) F(6,7,8) F(9,10,11) \
                   F(12,13,14) F(15,16,17) F(18,19,20) F(21,22,23)
__attribute__((noinline)) void kernel(const float *p, const unsigned *mask, float *out) {
    uint32x4_t m = vld1q_u32(mask);
#define LOAD(i) float32x4_t a##i = vld1q_f32(p + 4 * i);
#define LOAD3(i,j,k) LOAD(i) LOAD(j) LOAD(k)
    TRIPLES(LOAD3)
    // Keep the accumulator live, then alternate which select input must
    // survive. The mask itself cannot be overwritten until the last select.
#define STEP(i,j,k) { \
    float32x4_t y = vfmaq_f32(a##i, a##j, a##k); \
    float32x4_t z = vfmsq_f32(a##i, a##i, a##i); \
    float32x4_t selected = vbslq_f32(m, y, z); \
    vst1q_f32(out + 4 * (i / 3), vaddq_f32(selected, i % 2 ? y : z)); \
}
    TRIPLES(STEP)
}

int main(int argc, char **argv) {
    float x[96], want[32];
    unsigned mask[4] = {~0u, 0, 0, ~0u};
    for (int i = 0; i < 96; ++i) x[i] = i % 13 - 7 + argc;
    for (int i = 0; i < 32; ++i) {
        const float *p = x + 12 * (i / 4) + i % 4;
        float y = p[0] + p[4] * p[8], z = p[0] - p[0] * p[0];
        want[i] = (mask[i % 4] ? y : z) + (i / 4 % 2 ? y : z);
    }
    kernel(x, mask, x + 64);
    for (int i = 0; i < 32; ++i)
        if (x[64 + i] != want[i]) return i + 1;
    return 0;
}
