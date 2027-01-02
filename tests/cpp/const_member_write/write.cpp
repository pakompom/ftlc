#include <type_traits>

struct Range { unsigned size; };

void set_size(const Range* r) {
    *(unsigned*)&r->size = 5;
}

int main() {
    Range r{1};
    set_size(&r);
    static_assert(std::is_same_v<decltype(*(const unsigned*)&r.size), const unsigned&>);
    static_assert(std::is_same_v<decltype(*(volatile unsigned*)&r.size), volatile unsigned&>);
    return r.size != 5;
}
