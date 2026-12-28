#include "case.h"
#include <cstdio>
int main() {
    Convert v;
    if (v.get<int>() != 9 || v.get<short>() != 2 || v.get<unsigned>() != 0) return 1;
    Cell<int> c{0};
    c = 20;
    printf("%d %d %d\n", c.read(), Cell<char>{}.read(), Cell<bool>{}.read());
}
