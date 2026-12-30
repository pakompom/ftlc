#include "value.h"

int convert(int x) { return x; }
namespace registry {
int fetch();
// The provider's private header must not hide ::convert.
int converted() { return convert(fetch()); }
}

int main() {
    using namespace registry;
    // Only the other translation unit has declared registry::Value.
    Value value{converted()};
    return value.n != 17;
}
