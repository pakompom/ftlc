#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <thread>

extern "C" int next();
extern pthread_key_t key;
extern int dtors, drops;
extern thread_local int value;
void drop(void*);
void* visit(void*);

int main() {
    if (pthread_key_create(&key, drop) || next() != 31) return 1;
    void* h = dlopen("libworker.so", RTLD_NOW);
    if (!h || dlsym(h, "missing") || !dlerror() || dlerror()) return 2;
    using Invoke = int (*)(void* (*)(void*));
    auto invoke = (Invoke)dlsym(h, "invoke");
    Dl_info info;
    if (!invoke || !dladdr((void*)invoke, &info) || !info.dli_fname) return 3;
    // Both sides append a variable, forcing each new environment vector
    // to be visible across the library boundary.
    if (setenv("FTLC_TEST_MODE", "1", 1)) return 4;
    // Both thread creators must install TLS for both runtimes. Their
    // destructors must have run by the time the corresponding join returns.
    if (!invoke(visit) || dtors != 1 || drops != 1) return 5;
    const char* reply = getenv("FTLC_TEST_HOST");
    if (!reply || *reply != '2') return 6;
    int ok = 0;
    std::thread::id seen;
    std::thread t([&] { seen = std::this_thread::get_id(); visit(&ok); });
    auto id = t.get_id();
    t.join();
    if (!ok || seen != id || dtors != 2 || drops != 2) return 7;
    if (value != 10 || next() != 32 || pthread_key_delete(key)) return 8;
    return dlclose(h);
}
