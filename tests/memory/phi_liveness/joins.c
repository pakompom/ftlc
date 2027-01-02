#include <stdint.h>
#include <string.h>

// The first store after the join preserves the high half from each arm.
__attribute__((noinline)) static uint64_t update(unsigned code, uint32_t low) {
    uint64_t x;
    switch (code) {
        case 0: x = 1ull << 32; break;
        case 1: x = 2ull << 32; break;
        default: x = 3ull << 32; break;
    }
    memcpy(&x, &low, sizeof low);
    return x;
}

// Some paths read x before writing it. Others carry it across the back edge.
__attribute__((noinline)) static unsigned combine(unsigned n) {
    unsigned x = 1, total = 0;
    do {
        switch (n % 4) {
            case 0: x += 3; break;
            case 1: x *= 2; break;
            case 2: x = 7; break;
            default: continue;
        }
        if (n & 4) total += x;
    } while (--n);
    return total + x;
}

int main(void) {
    for (unsigned i = 0; i < 3; ++i)
        if (update(i, i + 2) != ((uint64_t)(i + 1) << 32 | (i + 2))) return 1;
    return combine(4) != 18 || combine(8) != 52;
}
