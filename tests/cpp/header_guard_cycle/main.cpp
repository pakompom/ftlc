// Entering through the cycle must create a counter private to this unit.
#include "outer.h"
int advance();
int main() { return advance() != 1 || next() != 1; }
