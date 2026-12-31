// Unrolling exposes adjacent 128-bit reads and repeated stores.
__attribute__((noinline)) void sum(float *restrict d, const float *restrict s) {
    for (int i = 0; i < 32; ++i) d[i] = s[i] + s[i+4];
}
__attribute__((noinline)) void fill(float *restrict d, const float *restrict s) {
    for (int i = 0; i < 32; ++i) d[i] = s[2];
}
// The stores and the sum of squares share a vector of two quotients.
static double input[2], output[2];
__attribute__((noinline)) double norm2(double a) {
    double x = (input[0] + a) / a, y = (input[1] + a) / a;
    output[0] = x;
    output[1] = y;
    return x*x + y*y;
}
int main(int argc, char **argv) {
    float a[36], b[32];
    for (int i = 0; i < 36; ++i) a[i] = i + argc;
    sum(b, a);
    for (int i = 0; i < 32; ++i) if (b[i] != 2*i + 6) return 1;
    fill(b, a);
    for (int i = 0; i < 32; ++i) if (b[i] != 3) return 2;
    input[0] = argc;
    input[1] = argc + 1;
    if (norm2(argc + 1) != 6.25 || output[0] != 1.5 || output[1] != 2) return 3;
    return 0;
}
