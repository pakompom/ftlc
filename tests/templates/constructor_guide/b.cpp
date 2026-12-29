#define EXTRA
#include "guard.h"
int cleanup() {
    int v = 0;
    { OnExit done{[&] { v = 5; }}; }
    return v;
}
