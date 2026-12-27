#include <cstdlib>
extern int calls, drops;
void* operator new(unsigned long n) { ++calls; return std::malloc(n); }
void operator delete(void* p) noexcept { ++drops; std::free(p); }
