#include <cstdlib>
extern unsigned char pool[65536];
extern int foreign;
extern int* watcher;
int owned(void*);
extern "C" {
void* take(size_t n) {
    static size_t pos = 16;
    if (n > sizeof(pool) - pos) return nullptr;
    if (watcher) ++*watcher;
    void* p = pool + pos;
    pos += (n + 63) & ~63UL;
    return p;
}
void* malloc(size_t) __attribute__((alias("take")));
void free(void* p) { if (p && !owned(p)) ++foreign; }
}
