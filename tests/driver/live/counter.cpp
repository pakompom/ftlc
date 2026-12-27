#include <stdio.h>
#include "value.h"
#ifdef VALUE
struct Counter { int n; int read(); };
__attribute__((export_name("leaf_abi"))) int leaf(int x) { return x + VALUE; }
int Counter::read() { return leaf(n) * 2; }
#endif
int main() { printf("%d\n", Counter{3}.read()); }
