#include <getopt.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
int optind = 0;
int getopt_long(int argc, char *const *argv, const char *spec, const struct option *opts, int *index) {
    return 42;
}
size_t strnlen(const char *s, size_t n) { optind = 7; return 23; }
#ifdef __cplusplus
}
#endif
