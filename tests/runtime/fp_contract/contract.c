#include <math.h>
#include <stdio.h>

// (1+h)*(1-h) rounds to 1 in the product's own precision.
volatile float h = 0x1p-13f;
volatile double k = 0x1p-27;
volatile float c = -1;

__attribute__((noinline)) float plus(float a, float b, float z) {
    float p = a * b;
    return z + p;
}
__attribute__((noinline)) double minus(double a, double b) { return a * b - 1; }
__attribute__((noinline)) double reverse(double a, double b) { return 1 - a * b; }

int main(void) {
#ifdef __aarch64__
    volatile float pos = 0.0f, neg = -0.0f;
    if (!signbit(fminf(pos, neg)) || signbit(fmaxf(neg, pos))) return 2;
#endif
    float p = plus(1+h, 1-h, c);
    double m = minus(1+k, 1-k), r = reverse(1+k, 1-k);
    if (p == 0 && m == 0 && r == 0) puts("separate");
    else if (p == -0x1p-26f && m == -0x1p-54 && r == 0x1p-54) puts("fused");
    else return 1;
    return 0;
}
