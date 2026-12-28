#include <cstdio>

__attribute__((weak)) int optional(int);
static int (*const saved)(int) = optional;

struct Hook { static __attribute__((weak)) int read(); };
int calls;
Hook& get() { static Hook h; ++calls; return h; }

int main() {
    if (saved != optional) return 1;
    if (get().read() != 1) return 2;
    std::printf("%d %d\n", optional ? optional(40) : -1, saved == nullptr ? -1 : saved(41));
}

int Hook::read() { return calls; }
