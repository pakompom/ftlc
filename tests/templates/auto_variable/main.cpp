#include "width.h"
#include "storage.h"
#include <type_traits>
#include <utility>
template<int I> consteval int read() { return width<Row> + I; }
template<int... I> constexpr int total(std::integer_sequence<int, I...>) {
    return (0 + ... + read<I>());
}
const unsigned long* other();
const unsigned long* other_storage();
const bool* trait();
int main() {
    if (total(std::make_integer_sequence<int, 100>{}) != 12950 || &width<Row> != other()) return 1;
    if (storage<Row> != sizeof(Row) || &storage<Row> == other_storage()) return 2;
    // The built-in variable template has its own address across translation units.
    const bool* p = &std::is_integral_v<Row>;
    return *p || *trait() || p != trait();
}
