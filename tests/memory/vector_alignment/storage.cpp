#include <cstdlib>
alignas(64) static unsigned char pool[64][2112];
static unsigned used;
extern "C" void* malloc(size_t n) {
    return n <= 2048 && used < 64 ? pool[used++] + 16 : nullptr;
}
extern "C" void* aligned_alloc(size_t al, size_t n) {
    if (n > 2048 || al > 64 || used == 64) return nullptr;
    return pool[used++] + (al == 32 ? 32 : 0);
}
extern "C" void free(void*) {}
