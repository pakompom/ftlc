#include "error.hpp"
int cleaned;
struct Prefix { long x; };
struct Hidden : Prefix, Error {
    Hidden() { x = 3; code = 41; }
    ~Hidden() { ++cleaned; }
};
void fail() { throw Hidden{}; }

// Error is inside a virtual base at a nonzero offset. Only the throwing
// unit knows both the virtual base pointer slot and the offset within it.
struct Indirect : virtual Hidden {};
struct Complete : Indirect { long extra[3] = {}; };
void fail_pointer() {
    static Complete object;
    Indirect* ptr = &object;
    throw ptr;
}
