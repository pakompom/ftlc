#include "base.hpp"
#include <cstdio>
struct Hidden : Base, Other {
    int x = 7;
    int get() override { return x; }
    int times(int y) override { return x * y; }
    ~Hidden() override { puts("destroyed"); }
};
Base *make() { return new Hidden; }
