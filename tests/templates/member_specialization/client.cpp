#include "case.h"
#include <cstdio>
int main() {
    Cell<int> c{0};
    c = 20;
    printf("%d %d %d\n", c.read(), Cell<char>{}.read(), Cell<bool>{}.read());
}
