#include <cstdio>
#define MODE 1
#include "via.h"
int first();
int before() { return VALUE; }

// Reopening the child under a different macro value must bypass the shared read.
#undef VALUE_H
#undef VALUE
#undef MODE
#define MODE 2
#include "value.h"
int main() { std::printf("%d %d %d\n", first(), before(), VALUE); }
