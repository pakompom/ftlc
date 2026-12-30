#define VALUE 10
#include "callback.h"
Callback first() { return next<int>; }
const int* address() { return &seed<int>; }
