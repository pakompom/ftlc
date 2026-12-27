#include <new>
#include <cstdlib>
extern int calls, drops;
void* operator new(unsigned long n, const std::nothrow_t&) noexcept { ++calls; return std::malloc(n); }
void operator delete(void* p, const std::nothrow_t&) noexcept { ++drops; std::free(p); }
void* operator new(unsigned long n, std::align_val_t a, const std::nothrow_t&) noexcept {
    calls += 2;
    return std::aligned_alloc((unsigned long)a, n);
}
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { drops += 2; std::free(p); }
