#include "events.h"
thread_local Event outside(2);
int read_local() {
    thread_local Event local(3);
    return local.n + shared.n;
}
