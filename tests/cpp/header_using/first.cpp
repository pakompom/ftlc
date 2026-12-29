#include "config.h"
using config::limit;
namespace config { int value = 5; }
namespace { using config::value; }
const unsigned* first() { return &limit; }
int* first_value() { return &value; }
