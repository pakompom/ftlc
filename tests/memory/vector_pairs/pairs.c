// Unrolling exposes adjacent 128-bit reads and repeated stores.
__attribute__((noinline)) void sum(float *restrict d, const float *restrict s) {
    for (int i = 0; i < 32; ++i) d[i] = s[i] + s[i+4];
}
__attribute__((noinline)) void fill(float *restrict d, const float *restrict s) {
    for (int i = 0; i < 32; ++i) d[i] = s[2];
}
int main(int argc, char **argv) {
    float a[36], b[32];
    for (int i = 0; i < 36; ++i) a[i] = i + argc;
    sum(b, a);
    for (int i = 0; i < 32; ++i) if (b[i] != 2*i + 6) return 1;
    fill(b, a);
    for (int i = 0; i < 32; ++i) if (b[i] != 3) return 2;
    return 0;
}
