#include <utility>

// Completing Iter at the declaration of range() binds n to the wrong alias.
using value_type = unsigned;
template<class T> struct Tree {
    struct Iter;
    std::pair<Iter, Iter> range() { return {{17}, {25}}; }
    using value_type = T;
};
template<class T> struct Tree<T>::Iter { value_type n; };

int main() {
    auto p = Tree<int>{}.range();
    return p.first.n - p.second.n >= 0;
}
