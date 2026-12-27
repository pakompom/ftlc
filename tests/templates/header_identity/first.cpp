// The first outer.h skips tag.h behind its guard. The second outer.h
// must still supply a fresh private type and variable.
#include "tag.h"
#include "outer.h"
bool first() { return ++local == 1 && tick<Tag>() == 1 && tick<int>() == 1; }
