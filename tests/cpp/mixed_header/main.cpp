// Reuse the first header read after a different initializer.
#define NUMBER 1
#include "record.h"
int first();
int second();
int main() { return first() != 1 || second() != 2 || record.value != 1; }
