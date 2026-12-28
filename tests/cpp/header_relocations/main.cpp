#define LAST nullptr
#include "table.h"

const char *first(int);
int main() {
    // Load both slots at runtime. The first must be rebased exactly once,
    // and the second must lose the relocation from the other unit.
    volatile int i = 0;
    if (first(i)[0] != 'o' || first(i + 1)[0] != 't') return 1;
    if (table[i + 1] != nullptr) return 2;
    return table[i][0] != 'o';
}
