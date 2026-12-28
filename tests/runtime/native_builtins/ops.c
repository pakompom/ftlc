#include <math.h>
#include <string.h>

__attribute__((noinline)) float measure(float *dst, const float *src) {
    memcpy(dst, src, 12 * sizeof(float));
    return fabsf(dst[11]);
}

int main(void) {
    float dst[12], src[12] = {7};
    src[11] = -3;
    return measure(dst, src) != 3 || dst[0] != 7 || dst[11] != -3;
}
