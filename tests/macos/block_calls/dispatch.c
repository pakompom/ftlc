#include <dispatch/dispatch.h>
#include <stdlib.h>

#if !defined(__BLOCKS__) || !__has_feature(blocks)
#error "Blocks must be enabled"
#endif

static int (^twice)(int) = ^int(int x) { return 2 * x; };

int check_dispatch(void) {
    __block int result = 0;
    __block int (^fib)(int) = ^int(int x) { return x < 2 ? x : fib(x - 1) + fib(x - 2); };
    dispatch_queue_t q = dispatch_queue_create("test", DISPATCH_QUEUE_SERIAL);
    dispatch_sync(q, ^{ result = twice(fib(8)); });
    dispatch_release(q);
    int values[] = {7, result, 15}, key = 42, dir = -1;
    int (^cmp)(const void*, const void*) = ^(const void* a, const void* b) {
        return dir * (*(const int*)a - *(const int*)b);
    };
    qsort_b(values, 3, sizeof(int), cmp);
    return bsearch_b(&key, values, 3, sizeof(int), cmp) != values;
}
