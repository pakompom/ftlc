#include <dlfcn.h>
#include <stdio.h>

int compare(const void *, const void *);

int main(void) {
    void *lib = dlopen("libc.so.6", RTLD_NOW);
    if (!lib) {
        if (!dlerror() || dlerror()) return 1;
        puts("static");
        return 0;
    }
    typedef int (*Compare)(const void *, const void *);
    typedef void (*Sort)(void *, size_t, size_t, Compare);
    Sort sort = (Sort)dlsym(lib, "qsort");
    Compare callback = __builtin_ftl_callback(compare);
    if (!sort || callback != compare) return 2;
    int a[] = {7, 3, 5};
    sort(a, 3, sizeof(int), callback);
    printf("%d %d %d\n", a[0], a[1], a[2]);
    return dlclose(lib);
}
