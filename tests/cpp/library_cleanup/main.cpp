#include <cstdio>
#include <cstdlib>

struct Text {
    char* p = nullptr;
    ~Text() { if (p) release(p); }
    [[gnu::noinline]] static void release(char* p) noexcept { std::free(p); }
};
[[gnu::noinline]] Text make(int i) {
    if (i > 5) throw i;
    Text t;
    t.p = (char*)std::malloc(8);
    t.p[0] = char(i);
    return t;
}
[[gnu::noinline]] int use(const Text& a, const Text& b, const Text& c) {
    if (a.p[0] == 1) throw 1;
    return a.p[0] + b.p[0] + c.p[0];
}
[[gnu::noinline]] int chain(int i) { return use(make(i), make(i + 1), make(i + 2)); }

int main() {
    for (int i = 0; i < 6; ++i)
        try { std::printf("%d\n", chain(i)); }
        catch (int x) { std::printf("caught %d\n", x); }
}
