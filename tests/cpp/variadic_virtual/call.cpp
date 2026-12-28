#include "api.h"

int run(Sink& s) {
    // Both the last named arguments and the variadic ones live on the stack.
    return s.receive(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11.0, 12);
}
