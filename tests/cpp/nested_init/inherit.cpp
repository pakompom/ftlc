#include <any>
#include <string>
#include <utility>
#include <vector>

template<class T> struct Plain : std::vector<T> {
    using std::vector<T>::vector;
    Plain() = default;
};

struct Derived : Plain<int> { using Plain<int>::Plain; };
struct Text : std::string { using std::string::string; };
struct Number : Plain<int> {
    using Plain<int>::Plain;
    operator int() & { return 42; }
};

// A viable initializer_list wins even over an exact match for each argument.
// A range or fill constructor has no such priority.
struct Ranked : std::vector<int> {
    using vector::vector;
    Ranked(int) : vector{11} {}
    Ranked(int, int) = delete;
    Ranked(int*, int*) : vector{12} {}
};
struct Pointers : std::vector<int*> {
    using vector::vector;
    Pointers(unsigned, int* p) : vector{p} {}
};
struct Blocked : std::vector<int> {
    using vector::vector;
    Blocked(std::initializer_list<int>) = delete;
};
template<class T> concept FromList = requires { T{1, 2}; };
static_assert(FromList<Ranked> && !FromList<Blocked>);

int count(Plain<unsigned long> v) { return int(v.size()); }

int check_inherit() {
    Plain<unsigned long> a{1, 2, 3}, one{5}, b{a}, c = {a}, d({a}), e{a.begin(), a.end()};
    if (one.size() != 1 || one[0] != 5 || b != a || c != a || d != a || e != a) return 6;
    if (count({a}) != 3 || count({1, 2}) != 2 || count({}) != 0) return 7;
    Plain<Plain<int>> nest{{1}, {2}}, copy{nest};
    if (copy.size() != 2 || copy[0].size() != 1) return 8;
    Plain<std::any> any{1, 2}, wrapped{any};
    if (any.size() != 2 || wrapped.size() != 1) return 9;
    Derived base{1, 2, 3, 4}, same{base};
    Plain<int> sliced{base};
    Text s{'h', 'i'}, s2{s};
    if (same.size() != 4 || sliced.size() != 4 || s2 != "hi") return 10;
    Number n{1, 2, 3}, element{n}, moved{std::move(n)};
    if (element.size() != 1 || element[0] != 42 || moved.size() != 3) return 11;
    int data[] = {7, 8};
    Ranked x{5}, y({5}), pair{1, 2}, range{data + 0, data + 2};
    Pointers fill{3u, &data[0]};
    if (x[0] != 5 || y[0] != 5 || pair.size() != 2 || range[0] != 12 || fill.size() != 1) return 12;
    return 0;
}
