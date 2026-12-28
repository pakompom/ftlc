#include "item.h"

template<auto P> struct Tag { static int call() { return invoke(P); } };
using Call = decltype(Tag<&Item<int>::value>{});
struct Key { Method p; };
template<Key K> struct Wrapped { static int call() { return invoke(K.p); } };
using Indirect = decltype(Wrapped<Key{&Item<int>::value}>{});
int main() { return Call::call() != 13 || Indirect::call() != 13; }
