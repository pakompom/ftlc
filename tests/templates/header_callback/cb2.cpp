#include "callback.h"
int first();
int main() { return first() != 1 || call<get>() != 1; }
