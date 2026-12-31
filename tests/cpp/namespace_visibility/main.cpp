#include "value.h"

int convert(int x) { return x; }
namespace registry {
struct Entry { int code; };
int fetch();
// The provider's private header must not hide ::convert.
int converted() { return convert(fetch()); }
}

namespace {
using namespace registry;
// A typedef in the private header must not hide registry::Entry here.
Entry make_entry(int code) { return {code}; }
}

int main() {
    using namespace registry;
    // Only the other translation unit has declared registry::Value.
    Value value{converted()};
    return make_entry(value.n).code != 17;
}
