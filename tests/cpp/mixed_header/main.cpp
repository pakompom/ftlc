// Reuse the first header read after a different initializer.
#define NUMBER 1
#include "record.h"
int first();
int second();
const int* first_limit();
int main() {
    if (first_limit() == &limit || &limit != &config::limit) return 1;
    return first() != 1 || second() != 2 || record.value != 1;
}
