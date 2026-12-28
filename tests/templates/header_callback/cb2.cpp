#include "callback.h"
int first();
int main() { return first() != 2 || call<get>() != 1 || invoke(tick) != 1; }
