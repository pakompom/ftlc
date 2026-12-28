struct Cursor {
    unsigned index, limit, stride;
    bool advance(unsigned& item) {
        if (index >= limit) return false;
        item = index;
        index += stride;
        if (index < item) index = limit;
        return true;
    }
};

extern "C" __attribute__((noinline)) unsigned scan(const unsigned* p, unsigned n, unsigned stride) {
    unsigned x = 0;
    // Unrelated setup puts scan over the ordinary caller limit before inlining.
    if (n > 1000) {
        const unsigned* q = p;
#define TEN(S) S S S S S S S S S S
        TEN(TEN(TEN(x = (x ^ *q++) * 16777619u;)))
    }
    Cursor cur{0, n, stride};
    for (;;) {
        unsigned i;
        if (!cur.advance(i)) break;
        x = (x + p[i]) * 3;
    }
    return x;
}

int main(int argc, char**) {
    unsigned a[] = {1, 7, 2, 8, 3};
    return scan(a, 5, argc + 1) != 54;
}
