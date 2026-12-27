#include <dlfcn.h>
#include "api.h"
#if !defined(RTLD_DEFAULT) || RTLD_GLOBAL != 8 || RTLD_LOCAL != 4 || RTLD_NOLOAD != 16 || RTLD_NODELETE != 128
#error Wrong dlfcn macros
#endif
int prepare(), finish();
Answer visit(int, int, double, double);
int main() {
    if ((long)RTLD_DEFAULT != -2 || (long)RTLD_NEXT != -1 ||
        (long)RTLD_SELF != -3 || (long)RTLD_MAIN_ONLY != -5) return 1;
    if (!dlsym(RTLD_DEFAULT, "getpid") || prepare()) return 2;
    void* h = dlopen("./libnative.dylib", RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!h || dlsym(h, "missing") || !dlerror() || dlerror()) return 3;
    using Invoke = int (*)(callback);
    auto invoke = (Invoke)dlsym(h, "invoke");
    Dl_info info;
    if (!invoke || !dladdr((void*)invoke, &info) || !info.dli_fname) return 4;
    if (!invoke(visit) || !finish()) return 5;
    return dlclose(h);
}
