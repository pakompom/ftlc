#include <dlfcn.h>
int main(void) {
    Dl_info info;
    return !dladdr((void *)&main, &info) || !info.dli_fname;
}
