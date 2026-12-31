typedef unsigned long long U;

__attribute__((noinline)) U extra_high(U x, U y) {
    U high = (U)(((unsigned __int128)x * y) >> 64);
    U p = (0 - (x >> 63)) * y;
    U q = (0 - (y >> 63)) * x;
    return high + p + high + q;
}

__attribute__((noinline)) U extra_sign(U x, U y) {
    U high = (U)(((unsigned __int128)x * y) >> 64);
    U p = (0 - (x >> 63)) * y;
    U q = (0 - (y >> 63)) * x;
    return high + p + p + q;
}

int main(void) {
    volatile U x = -3, y = -4;
    // The signed product is 12. Its high half is zero, leaving the extra term.
    if (extra_high(x, y) != (U)-7) return 1;
    if (extra_sign(x, y) != 4) return 2;
    return 0;
}
