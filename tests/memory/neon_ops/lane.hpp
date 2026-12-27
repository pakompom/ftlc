#include <arm_neon.h>

constexpr int lane = 3;

template<int I>
float weighted(float32x4_t a) {
    float32x4_t b = vabsq_f32(a);
    return vaddvq_f32(vfmaq_laneq_f32(b, vextq_f32(b, a, 1), b, I));
}
