#include <Block.h>
#include <pthread.h>

typedef int (^Unary)(int);
Unary make_adder(int n) { return Block_copy(^(int x) { return x + n; }); }
void release_adder(Unary b) { Block_release(b); }

static Unary saved;
void retain_block(Unary b) { saved = Block_copy(b); }

static void* worker(void* p) {
    *(int*)p = saved(5);
    Block_release(saved);
    return 0;
}

int invoke_saved(void) {
    int result = 0;
    pthread_t t;
    if (pthread_create(&t, 0, worker, &result) || pthread_join(t, 0)) return -1;
    return result;
}
