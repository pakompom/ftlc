#include <cstdio>

__attribute__((weak)) int optional(int);
static int (*const saved)(int) = optional;

int main() {
    if (saved != optional) return 1;
    std::printf("%d %d\n", optional ? optional(40) : -1, saved == nullptr ? -1 : saved(41));
}
