template<int *P> int tick() { static int n; return ++n; }
template<auto F> __attribute__((noinline)) int invoke() { return F(); }
struct Foo { template<int N> static int pick() { return N; } };
template<int N> inline constexpr auto shared = [] { static int n; return ++n; };
template<int N> static constexpr auto local = [] { static int n; return ++n; };
inline bool step(int i) {
    static int value;
    struct Counter { int next() { static int n; return ++n; } };
    auto next = []<int N>() { static int n; return ++n; };
    return ++value == i && tick<&value>() == i && Counter{}.next() == i
        && next.template operator()<1>() == i && next.template operator()<2>() == i;
}
