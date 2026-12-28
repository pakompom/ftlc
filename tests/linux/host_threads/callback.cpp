#include <pthread.h>

extern "C" int next();
pthread_key_t key;
int dtors, drops;
alignas(256) thread_local int value = 10;

struct Guard {
    ~Guard() { if (value == 11) ++dtors; }
};

void drop(void* p) { if (p == &value && value == 11) ++drops; }
void* visit(void* p) {
    thread_local Guard guard;
    if (next() == 31 && ++value == 11 && !pthread_setspecific(key, &value))
        *(int*)p = 1;
    return p;
}
