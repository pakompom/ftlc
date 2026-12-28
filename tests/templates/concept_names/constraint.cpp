#include <functional>
#include <span>

namespace local {
template<class T> concept function = sizeof(T) == 1;
template<class T> struct tag { static constexpr int value = 0; };
template<function T> struct tag<T> { static constexpr int value = 1; };
}

template<class T> concept span = sizeof(T) == sizeof(int);
template<span T> int twice(T x) { return 2 * x; }
template<span auto N> int plus(int x) { return x + N; }
template<auto N> int plus(int) { return -1; }

int main() {
    int data[] = {2, 4};
    std::span<int> view(data);
    return local::tag<char>::value != 1 || local::tag<int>::value != 0
        || plus<3>(twice(view[0])) != 7 || plus<'x'>(2) != -1;
}
