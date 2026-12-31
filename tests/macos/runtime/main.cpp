#include <dlfcn.h>
#include "api.h"
#if !defined(RTLD_DEFAULT) || RTLD_GLOBAL != 8 || RTLD_LOCAL != 4 || RTLD_NOLOAD != 16 || RTLD_NODELETE != 128
#error Wrong dlfcn macros
#endif
extern "C" unsigned long __ftl_tls_key;
int prepare(), finish(), twice(int);
Answer visit(int, int, double, double);
int main() {
    if ((long)RTLD_DEFAULT != -2 || (long)RTLD_NEXT != -1 ||
        (long)RTLD_SELF != -3 || (long)RTLD_MAIN_ONLY != -5) return 1;
    if (!dlsym(RTLD_DEFAULT, "getpid") || prepare()) return 2;
    // Darwin places the unnamed arguments on the stack, including doubles.
    using Format = int (*)(char*, unsigned long, const char*, ...);
    auto format = (Format)dlsym(RTLD_DEFAULT, "snprintf");
    char text[16];
    if (!format || format(text, sizeof(text), "%d %.1f", 7, 1.5) != 5 || text[0] != '7' || text[4] != '5') return 6;
    void* h = dlopen("./libnative.dylib", RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!h || dlsym(h, "missing") || !dlerror() || dlerror()) return 3;
    using Invoke = int (*)(callback, int (*)(int), unsigned long);
    auto invoke = (Invoke)dlsym(h, "invoke");
    Dl_info info;
    if (!invoke || !dladdr((void*)invoke, &info) || !info.dli_fname) return 4;
    callback entry = __builtin_ftl_callback(visit);
    if (entry != visit || !invoke(entry, twice, __ftl_tls_key) || !finish()) return 5;
    return dlclose(h);
}
