// The direct include makes the cycle skip counter.h in this unit.
#include "counter.h"
#include "outer.h"
int advance() { return next(); }
