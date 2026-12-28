enum Unrelated { Other };
#include "types.h"

int main() {
    wire::Packet a{11};
    Packet b{5};
    return wire::decode(&a) != 11 || wire::decode(wire::Read) != 7 || decode(&b) != -5;
}
