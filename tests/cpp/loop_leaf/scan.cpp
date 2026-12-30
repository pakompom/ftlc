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

struct Span { const unsigned* data; unsigned size, start; };

[[noreturn]] __attribute__((noinline)) void fail() { throw -1; }

inline unsigned at(const Span* s, unsigned i) {
    if (i >= s->size) fail();
    return s->data[s->start + i];
}

extern "C" __attribute__((noinline)) unsigned scan(const Span* s, unsigned n, unsigned stride) {
    unsigned x = 0;
    // Unrelated setup puts scan over the ordinary caller limit before inlining.
    if (s->size > 1000) {
        const unsigned* q = s->data;
#define TEN(S) S S S S S S S S S S
        TEN(TEN(TEN(x = (x ^ *q++) * 16777619u;)))
    }
    Cursor cur{0, n, stride};
    for (;;) {
        unsigned i;
        if (!cur.advance(i)) break;
        x = (x + at(s, i)) * 3;
    }
    return x;
}

int main(int argc, char**) {
    unsigned a[] = {0, 1, 7, 2, 8, 3};
    Span s{a, 5, 1};
    if (scan(&s, 5, argc + 1) != 54) return 1;
    try {
        scan(&s, 6, 1);
        return 2;
    } catch (int n) {
        return n != -1;
    }
}
