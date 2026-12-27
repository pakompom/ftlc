#include "case.h"
template<> int Cell<int>::read() const { return value + 1; }
template<> void Cell<int>::operator=(const int& v) { value = v * 2; }
