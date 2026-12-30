#include <mach/mach.h>
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>

_Static_assert(_POSIX_THREAD_ATTR_STACKSIZE > 0, "stack size attributes");

static int contains(pthread_t thread, const void *p) {
    uintptr_t top = (uintptr_t)pthread_get_stackaddr_np(thread);
    return (uintptr_t)p < top && top - (uintptr_t)p <= pthread_get_stacksize_np(thread);
}

static void *worker(void *arg) {
    pthread_t *main_thread = arg;
    thread_t self = pthread_mach_thread_np(pthread_self());
    if (!self || self == pthread_mach_thread_np(*main_thread)) return arg;
    return contains(*main_thread, arg) && contains(pthread_self(), &arg) ? 0 : arg;
}

int main(void) {
    thread_t port = 42;
    thread_array_t ports = &port;
    if (ports[0] != 42) return 1;
    pthread_t self = pthread_self(), child;
    void *result;
    return !contains(self, &self) || pthread_create(&child, 0, worker, &self)
        || pthread_join(child, &result) || result;
}
