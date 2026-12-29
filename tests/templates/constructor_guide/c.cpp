#include "guard.h"
int cleanup();
int main() { int value = cleanup(); Guard g(&value); return *g.p != 5; }
