#include "order.h"
#include <algorithm>

inline bool operator<(const Time& a, const Time& b) { return compare(a, b).sign < 0; }
inline bool operator>(const Time& a, const Time& b) { return compare(a, b).sign > 0; }

int main(int argc, char**) {
    // Keep both the inlined minimum and the subsequent comparisons. The
    // result of the call must be narrowed to the signed field in each one.
    Time a{argc}, b{argc + 1}, first = std::min(b, a);
    return b < first || !(a < b) || a > b;
}
