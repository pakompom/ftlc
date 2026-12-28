#include "value.h"

namespace registry { int fetch(); }

int main() {
    using namespace registry;
    // Only the other translation unit has declared registry::Value.
    Value value{fetch()};
    return value.n != 17;
}
