#include "lane.hpp"

extern "C" __attribute__((noinline)) float weighted_sum(const float *p) {
    return weighted<lane>(vld1q_f32(p));
}
