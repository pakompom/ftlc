#include "width.h"
#include <type_traits>
const unsigned long* other() { return &width<Row>; }
const bool* trait() { return &std::is_integral_v<Row>; }
