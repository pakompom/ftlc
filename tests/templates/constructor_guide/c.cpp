#include "guard.h"
int main() { int value = 5; Guard g(&value); return *g.p != 5; }
