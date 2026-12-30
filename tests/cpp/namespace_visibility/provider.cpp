#include "value.h"
#include "private.h"

namespace registry {
int convert(double) { return 0; }
namespace Value { constexpr int n = 17; }
int fetch() { return Value::n; }
}
