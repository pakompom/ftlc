#include <math.h>
#include <string.h>

// The product is halfway between floats. Adding b breaks the tie only
// when fmaf rounds directly to float.
volatile float a = 0x1.001p0f, b = 0x1p-60f, x = -2.25f;
unsigned char src[48], dst[48];

// The length becomes constant only after inlining this wrapper.
inline void *copy(void *d, const void *s, unsigned long n) { return __builtin_memcpy(d, s, n); }

int main() {
    if (fmaf(a, a, b) != 11 || sqrtf(-x) != 12 || fabsf(x) != 13 || floorf(x) != 14) return 1;
    if (__builtin_fmaf(a, a, b) != 0x1.002002p0f || __builtin_sqrtf(-x) != 1.5f
        || __builtin_fabsf(x) != 2.25f || __builtin_floorf(x) != -3.f) return 2;

    if (memcpy(dst, src, 48) != dst || dst[0] != 15 || memset(dst, 0, 48) != dst || dst[0] != 16) return 3;
    if (__builtin_memset(src, 7, sizeof src) != src || copy(dst, src, sizeof dst) != dst) return 4;
    for (unsigned i = 0; i < sizeof dst; ++i)
        if (dst[i] != 7) return 5;
    return 0;
}
