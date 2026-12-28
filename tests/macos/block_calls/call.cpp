#include "calls.h"

int apply(Unary b) { return b ? b(5) : -1; }
int apply(int (^)(double)) { return -2; }
int apply(int (*)(int)) { return -3; }
