// MIT License, see LICENSE
R"pas(
// Each partition sees the same runtime functions and can inline calls.
// Only the owner (PS_IMPORT_RUNTIME=0) defines mutable runtime state.
// A single translation unit keeps the ordinary inlining policy.
#ifdef PS_IMPORT_RUNTIME
#define PS_RTL inline
#define PS_LOCAL inline
#else
#define PS_RTL
#define PS_LOCAL static
#endif

#if defined(PS_TRACK_HEAP)
#if defined(__APPLE__) && !defined(__FTLC__)
#include <malloc/malloc.h>
PS_LOCAL size_t ps_block_size(void* p) { return malloc_size(p); }
#else
#include <malloc.h>
PS_LOCAL size_t ps_block_size(void* p) { return malloc_usable_size(p); }
#endif

// Track the usable capacity of blocks held by Pascal. FTLC's allocator can
// reuse blocks across threads. Its own caches are outside the Pascal heap.
#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern size_t ps_heap_live, ps_heap_peak;
#elif defined(PS_IMPORT_RUNTIME)
size_t ps_heap_live, ps_heap_peak;
#else
static size_t ps_heap_live, ps_heap_peak;
#endif
PS_LOCAL void ps_heap_resize(size_t old_size, size_t size) {
    if (old_size >= size) {
        if (old_size > size) __atomic_fetch_sub(&ps_heap_live, old_size-size, __ATOMIC_RELAXED);
        return;
    }
    size_t live = __atomic_add_fetch(&ps_heap_live, size-old_size, __ATOMIC_RELAXED);
    size_t peak = __atomic_load_n(&ps_heap_peak, __ATOMIC_RELAXED);
    while (peak < live && !__atomic_compare_exchange_n(&ps_heap_peak, &peak, live, false,
                                                       __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}
template<class T> T ps_heap_status() {
    size_t live = __atomic_load_n(&ps_heap_live, __ATOMIC_RELAXED);
    size_t peak = __atomic_load_n(&ps_heap_peak, __ATOMIC_RELAXED);
    if (live > peak) peak = live;
    // No separate free pool is reserved at the Pascal layer.
    return T{peak, peak, live, live, 0};
}
PS_LOCAL void* ps_malloc(size_t n) {
    void* p = malloc(n);
    if (p) ps_heap_resize(0, ps_block_size(p));
    return p;
}
PS_LOCAL void* ps_calloc(size_t n, size_t width) {
    void* p = calloc(n, width);
    if (p) ps_heap_resize(0, ps_block_size(p));
    return p;
}
PS_LOCAL void ps_dealloc(void* p) {
    if (!p) return;
    ps_heap_resize(ps_block_size(p), 0);
    free(p);
}
PS_LOCAL void* ps_reallocate(void* p, size_t bytes) {
    if (!bytes) { ps_dealloc(p); return nullptr; }
    size_t old_size = p ? ps_block_size(p) : 0;
    void* changed = realloc(p, bytes);
    if (changed) ps_heap_resize(old_size, ps_block_size(changed));
    return changed;
}
template<class T> T* ps_new() {
    T* p = new T{};
    ps_heap_resize(0, ps_block_size(p));
    return p;
}
template<class T> void ps_dispose(T* p) {
    if (!p) return;
    ps_heap_resize(ps_block_size(p), 0);
    delete p;
}
#else
// Ordinary Pascal programs pay no cost for the optional heap counters.
inline void* ps_malloc(size_t bytes) { return malloc(bytes); }
inline void* ps_calloc(size_t n, size_t width) { return calloc(n, width); }
inline void ps_dealloc(void* p) { free(p); }
inline void* ps_reallocate(void* p, size_t bytes) { return realloc(p, bytes); }
template<class T> T* ps_new() { return new T{}; }
template<class T> void ps_dispose(T* p) { delete p; }
#endif
)pas"
