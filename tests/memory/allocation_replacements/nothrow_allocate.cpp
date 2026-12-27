#include <new>
#include <cstdio>
int calls, drops;
struct Throws { Throws() { throw 7; } };
struct alignas(64) Aligned { Aligned() { throw 9; } };
int main() {
    try { (void)new(std::nothrow) Throws; }
    catch (int n) { std::printf("%d %d %d", calls, drops, n); }
    try { (void)new(std::nothrow) Aligned; }
    catch (int n) { std::printf(" %d %d %d", calls, drops, n); }
    volatile long count = 1L << 62;
    if (new(std::nothrow) int[count]) return 1;
}
