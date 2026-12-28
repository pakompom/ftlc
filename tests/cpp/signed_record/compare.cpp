#include "order.h"

Order compare(const Time& a, const Time& b) {
    static volatile unsigned char signs[] = {255, 0, 1};
    unsigned char c = signs[a.tick < b.tick ? 0 : a.tick == b.tick ? 1 : 2];
    return __builtin_bit_cast(Order, c);
}
