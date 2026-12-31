#include <pthread.h>
#include "api.h"
struct Request { callback fn; int (*twice)(int); pthread_key_t key; int ok; };
static void* worker(void* arg) {
    struct Request* r = arg;
    // The leaf can run before the first callback that needs a thread block.
    if (r->twice(21) != 42 || pthread_getspecific(r->key)) return 0;
    struct Answer a = r->fn(12, 1, 1.5, 2.0), b = r->fn(13, 2, 2.5, 3.0);
    r->ok = a.ok && a.value == 10 && a.total == 11 && b.ok && b.value == 11 && b.total == 13;
    return 0;
}
int invoke(callback fn, int (*twice)(int), pthread_key_t key) {
    struct Request jobs[2] = {{fn, twice, key, 0}, {fn, twice, key, 0}};
    pthread_t threads[2];
    for (int i = 0; i < 2; ++i)
        if (pthread_create(&threads[i], 0, worker, jobs+i)) return 0;
    for (int i = 0; i < 2; ++i)
        if (pthread_join(threads[i], 0)) return 0;
    return jobs[0].ok && jobs[1].ok;
}
