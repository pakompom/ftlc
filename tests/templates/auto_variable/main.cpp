#include "width.h"
#include <utility>
template<int I> consteval int read() { return width<Row> + I; }
template<int... I> constexpr int total(std::integer_sequence<int, I...>) {
    return (0 + ... + read<I>());
}
const unsigned long* other();
int main() {
    return total(std::make_integer_sequence<int, 100>{}) != 12950 || &width<Row> != other();
}
