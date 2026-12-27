#include "lane.hpp"
#include <cmath>

extern "C" __attribute__((noinline)) float weighted_sum(const float32_t *p) {
    return weighted<lane>(vld1q_f32(p));
}
