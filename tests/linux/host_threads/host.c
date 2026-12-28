#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

static _Thread_local int n = 30;
int next(void) { return ++n; }
void host_exit(void* result) { pthread_exit(result); }
__attribute__((constructor)) static void start(void) { setenv("FTLC_TEST_EARLY", "1", 1); }

int invoke(void* (*callback)(void*)) {
    const char* mode = getenv("FTLC_TEST_MODE");
    if (!mode || *mode != '1' || setenv("FTLC_TEST_HOST", "2", 1)) return 0;
    pthread_t thread;
    int ok = 0;
    if (pthread_create(&thread, 0, callback, &ok)) return 0;
    return !pthread_join(thread, 0) && ok;
}

__attribute__((destructor)) static void finish(void) { puts("host done"); }
