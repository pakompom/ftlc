#include <cstdio>

int calls;
int value() { return 7; }
int run();
int main() {
    if (run() != 7 || calls != 1) return 1;
#if defined(__cpp_exceptions) && defined(__EXCEPTIONS) && __has_feature(cxx_exceptions)
    puts("on");
#elif !defined(__cpp_exceptions) && !defined(__EXCEPTIONS) && !__has_feature(cxx_exceptions)
    puts("off");
#else
#error inconsistent exception support
#endif
}
