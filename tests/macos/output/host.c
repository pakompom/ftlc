#include <dlfcn.h>
#include <pthread.h>

typedef struct { double x, y; } Pair;
typedef Pair Adjust(Pair, int (*)(int), int *);
static int twice(int n) { return n * 2; }
static int events;
#ifndef LINK
static Adjust *adjust;
static pthread_key_t key;
static void last_call(void *p) {
    // When the host's destructor runs before the plugin's, the callback
    // must still see the worker's first call in its thread-local counter.
    if (!events && adjust((Pair){2.5, 1}, twice, p).y != 11) events = -1;
}
static void *worker(void *unused) {
    if (pthread_setspecific(key, &events)) return &events;
    Pair p = adjust((Pair){2.5, 1}, twice, &events);
    return p.y == 10 ? 0 : &events;
}
#endif

static int probe(int expected, int public_data) {
#ifdef LINK
    extern int bias;
    extern Adjust adjust;
    int *data = &bias;
#else
    void *lib = dlopen("./liboutput.dylib", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return 1;
    adjust = dlsym(lib, "adjust");
    int *data = dlsym(lib, "bias");
    if (!adjust || !data || dlsym(lib, "ready") || dlsym(lib, "initial")) return 2;
    if (!!dlsym(lib, "ordinary") != public_data || !!dlsym(lib, "get_ordinary") != public_data) return 8;
#endif
    if (*data != 4) return 3;
    *data = 9;
    events = 0;
    Pair p = adjust((Pair){2.5, 1}, twice, &events);
    if (p.x != 2.5 + 2 * expected || p.y != 10) return 4;
#ifndef LINK
    // Worker TLS, then loader TLS, atexit and static destruction.
    pthread_t tid;
    void *result;
    if (pthread_key_create(&key, last_call) || pthread_create(&tid, 0, worker, 0) || pthread_join(tid, &result)) return 5;
    if (pthread_key_delete(key) || result || events != 1) return 6;
    if (dlclose(lib) || events != 1123) return 7;
#endif
    return 0;
}

int main(int argc, char **argv) {
    int expected = argv[1][0] - '0';
#ifndef LINK
    int first = probe(expected, argc > 2);
    if (first) return first;
#endif
    return probe(expected, argc > 2);
}
