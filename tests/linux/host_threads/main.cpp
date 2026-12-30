#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <thread>
#include <time.h>
#include <unistd.h>

extern "C" int next();
extern "C" int watch_fork(), fork_stage();
extern char** environ;
extern "C" void host_exit(void*);
extern pthread_key_t key;
extern int dtors, drops;
extern thread_local int value;
void drop(void*);
void* visit(void*);

int main(int, char**, char** envp) {
    // fork must run the shared library's handlers in both processes.
    if (watch_fork()) return 12;
    pid_t pid = fork();
    if (pid == 0) _exit(fork_stage() != 1);
    int status;
    if (pid < 0 || waitpid(pid, &status, 0) != pid || status || fork_stage() != 3) return 13;
    if (pthread_key_create(&key, drop) || next() != 31) return 1;
    void* h = dlopen("libworker.so", RTLD_NOW);
    if (!h || dlsym(h, "missing") || !dlerror() || dlerror()) return 2;
    using Invoke = int (*)(void* (*)(void*));
    auto invoke = (Invoke)dlsym(h, "invoke");
    Dl_info info;
    if (!invoke || !dladdr((void*)invoke, &info) || !info.dli_fname) return 3;
    // Both sides append a variable, forcing each new environment vector
    // to be visible across the library boundary.
    if (envp != environ || !getenv("FTLC_TEST_EARLY") || setenv("FTLC_TEST_MODE", "1", 1)) return 4;
    // Both thread creators must install TLS for both runtimes. Their
    // destructors must have run by the time the corresponding join returns.
    if (!invoke(visit) || dtors != 1 || drops != 1) return 5;
    char** entry = environ;
    while (entry && *entry && strcmp(*entry, "FTLC_TEST_HOST=2")) ++entry;
    if (!entry || !*entry || clearenv() || environ) return 6;
    int ok = 0;
    std::thread::id seen;
    std::thread t([&] { seen = std::this_thread::get_id(); visit(&ok); });
    auto id = t.get_id();
    t.join();
    if (!ok || seen != id || dtors != 2 || drops != 2) return 7;
    // Exiting through the shared library bypasses the worker's return path.
    pthread_t worker;
    void* result = nullptr;
    ok = 0;
    static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
    // The system thread must use the supplied stack without a guard page.
    alignas(4096) static unsigned char stack[1 << 20];
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) || pthread_attr_setstack(&attr, stack, sizeof stack)) return 8;
    pthread_mutex_lock(&gate);
    if (pthread_create(&worker, &attr, [](void* p) -> void* {
        pthread_mutex_lock(&gate);
        pthread_mutex_unlock(&gate);
        if ((unsigned long)&p - (unsigned long)stack >= sizeof stack) return nullptr;
        pthread_attr_t actual;
        size_t guard;
        if (pthread_getattr_np(pthread_self(), &actual) || pthread_attr_getguardsize(&actual, &guard) || guard) return nullptr;
        pthread_attr_destroy(&actual);
        host_exit(visit(p));
        return nullptr;
    }, &ok)) return 8;
    pthread_attr_destroy(&attr);
    timespec deadline{};
    if (pthread_tryjoin_np(worker, &result) != EBUSY ||
        pthread_clockjoin_np(worker, &result, CLOCK_MONOTONIC, &deadline) != ETIMEDOUT) return 9;
    pthread_mutex_unlock(&gate);
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 2;
    if (pthread_timedjoin_np(worker, &result, &deadline) || result != &ok || !ok || dtors != 3 || drops != 3) return 10;
    if (value != 10 || next() != 32 || pthread_key_delete(key)) return 11;
    return dlclose(h);
}
