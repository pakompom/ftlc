#include <arm_neon.h>

// One function combines straight-line scalar code, an integer loop
// with a scalar tail, and an explicit NEON operation on their results.
__attribute__((noinline)) void mix(unsigned *restrict out, const unsigned *restrict x, int n) {
    out[0] = x[0] ^ x[4];
    out[1] = x[1] ^ x[5];
    out[2] = x[2] ^ x[6];
    out[3] = x[3] ^ x[7];
    for (int i = 4; i < n; ++i) out[i] = x[i] + 7;
    vst1q_u32(out, vsubq_u32(vld1q_u32(out), vrev64q_u32(vld1q_u32(out + 4))));
}

int main(void) {
    unsigned x[67], out[67];
    volatile int n = 67; // Keep a runtime loop bound with a three-element tail.
    for (unsigned i = 0; i < 67; ++i) x[i] = 37 * i + 1;
    mix(out, x, n);
    for (unsigned i = 0; i < 4; ++i)
        if (out[i] != (x[i] ^ x[4 + i]) - (x[4 + (i ^ 1)] + 7)) return 1;
    for (unsigned i = 4; i < 67; ++i)
        if (out[i] != x[i] + 7) return 2;
    return 0;
}
