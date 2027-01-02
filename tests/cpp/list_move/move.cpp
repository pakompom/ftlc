#include <forward_list>
#include <list>
#include <memory>
#include <memory_resource>
#include <vector>

// The reference prevents assignment and the unique_ptr elements prevent copying.
struct Batch {
    Batch(int& n) : total(n) {}
    int& total;
    std::vector<std::unique_ptr<int>> parts;
};

int main() {
    int n = 3;
    std::list<Batch> a, b;
    b.emplace_back(n);
    auto* back = &b.back();
    a = std::move(b);
    std::forward_list<Batch> c, d;
    d.emplace_front(n);
    auto* front = &d.front();
    c = std::move(d);
    if (a.size() != 1 || &a.front() != back || c.empty() || &c.front() != front) return 1;

    // Unequal allocators that do not propagate still need to move each element.
    std::pmr::monotonic_buffer_resource first, second;
    std::pmr::list<int> e({1, 2, 3}, &first), f(&second);
    auto* list_node = &e.front();
    f = std::move(e);
    std::pmr::forward_list<int> g({4, 5}, &first), h(&second);
    auto* forward_node = &g.front();
    h = std::move(g);
    if (f.empty() || h.empty() || &f.front() == list_node || &h.front() == forward_node) return 2;
    int sum = 0;
    for (int i : f) sum += i;
    for (int i : h) sum += i;
    return sum != 15 || f.get_allocator().resource() != &second || h.get_allocator().resource() != &second;
}
