#include "copy.h"
#include <cmath>
// In a mixed build the lazy body of log10 switches to the C runtime.
double logarithm(double x) { return std::log10(x); }
