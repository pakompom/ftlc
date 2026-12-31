#include <pthread.h>
#include "api.h"
static pthread_key_t key;
static int cpp_done, key_done;
static thread_local int value = 9;
struct Counter {
    int total = 10;
    ~Counter() {
        if (total == 13 && value == 11) __atomic_fetch_add(&cpp_done, 1, __ATOMIC_SEQ_CST);
    }
};
static thread_local Counter count;
static void drop(void* p) {
    if (p == &value && value == 11) __atomic_fetch_add(&key_done, 1, __ATOMIC_SEQ_CST);
}
int prepare() { return pthread_key_create(&key, drop); }
int twice(int x) { return 2 * x; }
int finish() {
    return !pthread_key_delete(key) && value == 9 && cpp_done == 2 && key_done == 2;
}
Answer visit(int i, int j, double a, double b) {
    int old = value++;
    count.total += j;
    if (j == 1 && pthread_setspecific(key, &value)) return {};
    return {value, count.total, i == old+3 && j == old-8 && a == j+0.5 && b == j+1 &&
                                pthread_self() && pthread_getspecific(key) == &value};
}
