#include "api.h"

int main() {
    Scale s;
    if (Scale::width<int>() != sizeof(int) || Scale::kind((int*)nullptr) != 7 || factor<3>(2) != 6) return 1;
    return math::reset() != 0 || math::value(5) != 5 || s.product<2>() != 18 ||
           s.apply(Count<3>{}) != 3 || s.apply<Tag>(Count<3>{}, 4) != 12;
}
