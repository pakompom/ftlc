#include "counters.h"
template<> constexpr int limit<int>() { return 7; }
template<> int seed<int>() { return 11; }
static_assert(limit<int>() == 7);
bool first() { return seed<int>() == 11 && local(1) == 1 && local(1) == 2 && shared(1) == 1; }
