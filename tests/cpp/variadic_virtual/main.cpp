#include "api.h"
#include <stdarg.h>

struct First { virtual int id() { return 1; } };
struct Child : First, Sink {
    int data = 14;
    int receive(int a, int b, int c, int d, int e, int f, int g, int h, int i, ...) override {
        va_list ap;
        va_start(ap, i);
        int j = va_arg(ap, int);
        double k = va_arg(ap, double);
        int l = va_arg(ap, int);
        va_end(ap);
        return a + b + c + d + e + f + g + h + i + j + int(k) + l + data;
    }
};

int main() {
    Child c;
    return run(c) != 92;
}
