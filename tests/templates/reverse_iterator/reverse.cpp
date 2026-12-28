#include <iterator>
#include <ranges>
#include <vector>

template<class T> struct Buffer {
    using reverse_iterator = std::reverse_iterator<T*>;
    T* end;
    reverse_iterator rbegin() const { return reverse_iterator(end); }
};

struct Flags { unsigned bits; };
Flags operator|(Flags a, Flags b) { return {a.bits | b.bits}; }

int main() {
    unsigned a[]{1, 2, 4};
    auto i = Buffer<unsigned>{a + 3}.rbegin();
    i[1] = 8; // The delayed operator[] must still return a reference.
    auto view = std::vector<unsigned>{*i, *(1 + i), i[2]} | std::views::take(2);
    Flags result{};
    for (auto bits : view) result = result | Flags{bits};
    return a[1] != 8 || result.bits != 12;
}
