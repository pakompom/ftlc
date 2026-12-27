#include <cstdio>
#include <cstdlib>
int between() { atexit([] { printf("between "); }); return 2; }
