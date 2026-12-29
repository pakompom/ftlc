#include "config.h"
using config::limit;
namespace { using config::value; }
const unsigned* first();
int* first_value();
int main() {
    if (first_value() != &value || value != 5) return 1;
    // Both names refer to this unit's copy, distinct from the first unit's.
    if (&limit != &config::limit || &shared::limit != &config::limit) return 1;
    return first() == &limit || *first() != limit;
}
