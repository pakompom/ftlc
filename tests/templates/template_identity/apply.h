#include <algorithm>
template<class F> __attribute__((noinline)) int apply(F f) { return f(); }
template<auto F> __attribute__((noinline)) int call() { return F(); }
struct Caller {
    template<auto F> static __attribute__((noinline)) int run() { return F(); }
};
template<class T> int count() { static int n; return ++n; }
inline int shared() {
    auto tag = [] {};
    return count<decltype(tag)>();
}
