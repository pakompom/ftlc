#include "item.h"

template<auto P> struct Tag { static int call() { return invoke(P); } };
using Call = decltype(Tag<&Item<int>::value>{});
int main() { return Call::call() != 13; }
