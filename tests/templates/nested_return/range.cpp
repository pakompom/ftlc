#include <tuple>
#include <utility>
#include <variant>

// Completing Iter in any return type binds n to the global unsigned alias.
using value_type = unsigned;
template<class T> struct Tree {
    struct Iter;
    std::pair<Iter, Iter> range() { return {{17}, {25}}; }
    std::tuple<int, Iter> entry() { return {0, Iter{17}}; }
    std::variant<int, Iter> result() { return Iter{17}; }
    using value_type = T;
};
template<class T> struct Tree<T>::Iter { value_type n; };

int main() {
    Tree<int> t;
    auto p = t.range();
    if (p.first.n - p.second.n >= 0) return 1;
    if (std::get<1>(t.entry()).n - 25 >= 0) return 2;
    return std::get<1>(t.result()).n - 25 >= 0;
}
