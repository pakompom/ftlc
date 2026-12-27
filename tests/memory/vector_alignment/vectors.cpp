#include <vector>
struct Plain { long a[8]; };
struct alignas(32) Half { long a[8]; };
struct alignas(64) Full { long a[8]; };
__attribute__((noinline)) int offset(const void* p) { return (unsigned long)p % 64; }
template<class T> bool test(int expected) {
    std::vector<T> v;
    v.reserve(1);
    if (offset(v.data()) != expected) return false;
    v.push_back({{42}});
    v.resize(32);
    if (offset(v.data()) != expected) return false;
    std::vector<std::vector<T>> nested;
    nested.push_back(v);
    auto copy = nested;
    return offset(copy[0].data()) == expected && copy[0][0].a[0] == 42 && copy[0][31].a[0] == 0;
}
int main() { return !(test<Plain>(16) && test<Half>(32) && test<Full>(0)); }
