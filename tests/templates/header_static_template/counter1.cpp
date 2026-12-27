#include "counters.h"
bool first() { return local(1) == 1 && local(1) == 2 && shared(1) == 1; }
