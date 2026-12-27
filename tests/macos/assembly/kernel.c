#include <arm_neon.h>

// A listing does not require main or a definition of every callee.
extern void consume(float);
void send(float x) { consume(x); }

float32x4_t mix(float32x4_t a, float32x4_t b, float weight) {
    // The broadcast can be either factor. The accumulator stays first.
    return vfmaq_f32(a, vdupq_n_f32(weight), b);
}
