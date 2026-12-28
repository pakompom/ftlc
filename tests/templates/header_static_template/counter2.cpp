#include "counters.h"
template<> constexpr int limit<int>() { return 9; }
template<> int seed<int>() { return 3; }
static_assert(limit<int>() == 9);
bool first();
int main() { return !first() || seed<int>() != 3 || local(1) != 1 || shared(1) != 2; }
