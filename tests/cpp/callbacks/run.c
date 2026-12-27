#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include "state.h"
extern int (*read_state)(void);
static void *worker(void *unused) {
    errno = 99;
    state += STEP;
    return (void *)(long)read_state();
}
void run(const char *s) {
    pthread_t t;
    void *value;
    if (pthread_create(&t, 0, worker, 0) || pthread_join(t, &value)) return;
    printf("%s %.2f %ld %d\n", s, 1.5, (long)value, read_state());
}
