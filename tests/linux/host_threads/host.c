#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

static _Thread_local int n = 30;
int next(void) { return ++n; }
void host_exit(void* result) { pthread_exit(result); }
__attribute__((constructor)) static void start(void) { setenv("FTLC_TEST_EARLY", "1", 1); }

static int stage;
static void before_fork(void) { stage = 2; }
static void in_parent(void) { ++stage; }
static void in_child(void) { --stage; }
int watch_fork(void) { return pthread_atfork(before_fork, in_parent, in_child); }
int fork_stage(void) { return stage; }

int invoke(void* (*callback)(void*)) {
    const char* mode = getenv("FTLC_TEST_MODE");
    if (!mode || *mode != '1' || setenv("FTLC_TEST_HOST", "2", 1)) return 0;
    pthread_t thread;
    int ok = 0;
    if (pthread_create(&thread, 0, callback, &ok)) return 0;
    return !pthread_join(thread, 0) && ok;
}

__attribute__((destructor)) static void finish(void) { puts("host done"); }
