#include <iterator>
#include <memory>
#include <string>
#include <vector>

template<class T> struct Vec : std::vector<T> {
    using Base = std::vector<T>;
    using Base::Base;
    Vec() = default;
    Vec(Base&& v) : Base(std::move(v)) {}
    template<class U> Vec(Vec<U>&& v) : Base(std::move(v)) {}
};

struct Value {
    Value(int v) : n(v) {}
    int n;
};

int insert(const Vec<Vec<Value>>& v) { return int(v.size()) * 10 + v[0][0].n; }
int insert(Vec<Vec<std::unique_ptr<Value>>>&&) { return -1; }
int insert(const std::string&) { return -2; }

int pick(const std::vector<std::vector<Value>>& v) { return v[1][1].n; }
int pick(const std::string& s) { return int(s.size()); }

int rows(const std::vector<std::vector<int>>& v) { return int(v.size()); }
int rows(const std::vector<std::vector<std::string>>&) { return -1; }

int last(const std::vector<std::vector<int>>& v) { return v[0].back() * 10 + v[1].back(); }
int last(double) { return -1; }

int count_items(const std::vector<int>&) { return -1; }
int count_items(const std::vector<std::string>& v) { return int(v.size()); }

int length(const std::string& s) { return int(s.size()); }
int length(double) { return -1; }

// With only inherited constructors, a row still accepts an element list.
struct Row : std::vector<int> { using vector::vector; };
int read(const std::vector<Row>& v) { return v[1][0]; }
int read(double) { return -1; }

int check_inherit();

int main() {
    Vec<Vec<int>> nest{{1, 2}, {3}};
    if (nest.size() != 2 || nest[0].size() != 2) return 1;
    if (insert({{Value(1)}, {Value(2)}, {Value(3)}}) != 31) return 2;
    if (pick({{4, 7}, {5, 8}}) != 8 || pick({"a", 1}) != 1) return 3;
    if (rows({{1, 2}, {3}}) != 2 || rows({{"a"}, {"b", "c"}}) != -1) return 4;
    if (read({{1, 2}, {3, 4}}) != 3) return 5;
    if (count_items({{"x"}, {"y"}}) != 2 || count_items({3, {"a"}}) != 3) return 13;
    const char text[] = "abc";
    if (length({std::counted_iterator(text, 3), {text + 3, 0}}) != 3) return 14;
    int data[] = {1, 2, 3};
    if (last({{data, data + 3}, {data, {data + 2}}}) != 32) return 15;
    std::initializer_list<int> values{6, 7};
    if (last({{values}, {std::from_range, data}}) != 73) return 16;
    std::allocator<int> alloc;
    if (last({{{1, 2}, alloc}, {data, data + 3, alloc}}) != 23) return 17;
    return check_inherit();
}
