#include <stdint.h>
#include <sys/mman.h>

static_assert(MADV_FREE == 5 && MADV_FREE_REUSABLE == 7 && MADV_FREE_REUSE == 8);

int main() {
    const unsigned size = 1 << 20;
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) return 1;
    if (madvise(p, size, MADV_FREE_REUSABLE)) return 2;
    if (madvise(p, size, MADV_FREE_REUSE)) return 3;
    if (madvise(p, size, MADV_FREE)) return 4;
#ifdef __aarch64__
    uintptr_t t = 0;
    asm volatile("mrs %x0, tpidrro_el0" : "=r"(t) :: "memory");
    if (!t) return 5;
#endif
    return munmap(p, size);
}
