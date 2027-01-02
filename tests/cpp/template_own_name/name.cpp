#include <map>

namespace app {
template <class T> struct list {
    T value{};
    list& operator=(const list& o) { value = o.value; return *this; }
};
template <class map> struct key {
    map m;
    map get() const { map r = m; return r; }
    bool operator<(const key& o) const { return m < o.m; }
};
struct cache { std::map<key<int>, list<int>> blocks; };
}

int main() {
    // Instantiation from std must keep both the class name and the type parameter.
    app::cache c;
    c.blocks[app::key<int>{3}].value = 2;
    app::list<int> a;
    a = c.blocks.begin()->second;
    return a.value != 2 || c.blocks.begin()->first.get() != 3;
}
