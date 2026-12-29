template<int N> struct Item {};
template<int N> int dispatch(Item<N> v, long long) noexcept(noexcept(dispatch(v, 0L)));
template<int N> int dispatch(Item<N>, long) noexcept(N == 2) {
    if constexpr (N == 3) throw 11;
    return N * 2;
}
template<int M> int dispatch(Item<M> v, long long) noexcept(noexcept(dispatch(v, 0L))) {
    return dispatch(v, 0L) + 1;
}

template<class T> concept NoThrow = requires(T x) { { dispatch(x, 0LL) } noexcept; };
static_assert(NoThrow<Item<2>> && !NoThrow<Item<3>>);

struct Receiver {
    void test() const;
    void test() noexcept;
    template<class T> void run(T) const noexcept(noexcept(this->test())) {}
};
static_assert(!noexcept(Receiver{}.run(0)));

int main() {
    int (*fn)(Item<2>, long long) noexcept = &dispatch<2>;
    if (dispatch(Item<2>{}, 0L) != 4 || fn({}, 0LL) != 5) return 1;
    try { dispatch(Item<3>{}, 0LL); } catch (int i) { return i != 11; }
    return 2;
}
