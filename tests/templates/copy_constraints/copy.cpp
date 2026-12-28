#include <initializer_list>
#include <type_traits>
#include <utility>

template<class T> struct Table { Table(std::initializer_list<std::pair<int, T>>); };

struct Entry {
    int n;
    Entry(int n) : n(n) {}
    Entry(const Entry &o) : n(o.n) {}
    template<class T> requires(sizeof(Table<std::remove_cvref_t<T>>) > 0)
    Entry(T &&) : n(-1) {}
};

// Instantiating Table<Entry> during this probe would ask for the same
// conversion again while determining whether the pair constructor is explicit.
static_assert(std::is_convertible_v<const Entry &, Entry>);
std::pair<int, Entry> make(const int &key, const Entry &value) { return {key, value}; }

int main() {
    Entry e(37);
    Entry other(e); // For a mutable lvalue the forwarding constructor wins.
    return make(5, e).second.n != 37 || other.n != -1;
}
