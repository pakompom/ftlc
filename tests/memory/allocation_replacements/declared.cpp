#include <cstdio>
#include <new>
void* operator new(unsigned long);
void operator delete(void*) noexcept;
int calls, drops;
template<class T> void release() {
    void* (*get)(unsigned long) = &::operator new;
    void (*drop)(void*) noexcept = &::operator delete;
    drop(get(sizeof(T)));
}
int main() {
    ::operator delete(::operator new(12));
    release<int>();
    void* (*place)(unsigned long, void*) noexcept = &::operator new;
    if (place(sizeof calls, &calls) != &calls) return 1;
    std::printf("%d %d", calls, drops);
}
