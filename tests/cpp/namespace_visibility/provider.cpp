#include "value.h"

namespace registry {
namespace Value { constexpr int n = 17; }
int fetch() { return Value::n; }
}
