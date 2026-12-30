#include "width.h"
#include "storage.h"
#include <type_traits>
const unsigned long* other() { return &width<Row>; }
const unsigned long* other_storage() { return &storage<Row>; }
const bool* trait() { return &std::is_integral_v<Row>; }
