#include <pthread.h>
#include "api.h"
struct Request { callback fn; int ok; };
static void* worker(void* arg) {
    struct Request* r = arg;
    struct Answer a = r->fn(12, 1, 1.5, 2.0), b = r->fn(13, 2, 2.5, 3.0);
    r->ok = a.ok && a.value == 10 && a.total == 11 && b.ok && b.value == 11 && b.total == 13;
    return 0;
}
int invoke(callback fn) {
    struct Request jobs[2] = {{fn, 0}, {fn, 0}};
    pthread_t threads[2];
    for (int i = 0; i < 2; ++i)
        if (pthread_create(&threads[i], 0, worker, jobs+i)) return 0;
    for (int i = 0; i < 2; ++i)
        if (pthread_join(threads[i], 0)) return 0;
    return jobs[0].ok && jobs[1].ok;
}
