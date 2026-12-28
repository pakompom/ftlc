struct Sample { double x, sum, weighted; };

__attribute__((noinline)) void update(struct Sample *s, int n) {
    for (int i = 0; i < n; ++i) {
        double x = s[i].x;
        double w = 1.0 / (x * __builtin_sqrt(x));
        s[i].sum += w;
        s[i].weighted += w * x;
    }
}

int main(void) {
    struct Sample s[] = {{4, 1, 2}, {1, 3, 5}};
    volatile int n = 2;  // Keep the loop even with interprocedural constant propagation.
    update(s, n);
    return s[0].sum != 1.125 || s[0].weighted != 2.5
        || s[1].sum != 4 || s[1].weighted != 6;
}
