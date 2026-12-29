template<int N> struct Item {};
template<int N> void bad(Item<N> v) noexcept(noexcept(bad(v))) {}
int main() { bad(Item<2>{}); }
