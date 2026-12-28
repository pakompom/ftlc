#include "case.h"
template<> int Cell<int>::read() const { return value + 1; }
template<> void Cell<int>::operator=(const int& v) { value = v * 2; }
template<> int Convert::get<int>() const { return 9; }
