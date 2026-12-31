#define ARGS long a, long b, long c, long d, long e, long f, long g, long h, long i, long j, long k

__attribute__((noinline)) long leaf(ARGS) {
    return a + b + c + d + e + f + g + h + i + 10*j + 100*k;
}

__attribute__((noinline)) long pass(ARGS) {
    // i always stays in its incoming slot. Only one call forwards j and k.
    if (a) {
        [[clang::musttail]] return leaf(a, b, c, d, e, f, g, h, i, j, k);
    }
    [[clang::musttail]] return leaf(a, b, c, d, e, f, g, h, i, k, j);
}

int main(int argc, char **argv) {
    long i = argc + 8, j = argc + 9, k = argc + 10;
    if (pass(argc, 2, 3, 4, 5, 6, 7, 8, i, j, k) != 36 + 9 + 100 + 1100) return 1;
    if (pass(argc - 1, 2, 3, 4, 5, 6, 7, 8, i, j, k) != 35 + 9 + 110 + 1000) return 2;
    return 0;
}
