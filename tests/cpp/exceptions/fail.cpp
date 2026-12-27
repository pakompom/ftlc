#include "error.hpp"
int cleaned;
struct Prefix { long x; };
struct Hidden : Prefix, Error {
    Hidden() { x = 3; code = 41; }
    ~Hidden() { ++cleaned; }
};
void fail() { throw Hidden{}; }
