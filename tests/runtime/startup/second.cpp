#define _GNU_SOURCE
#include <errno.h>
#include <cstdio>
struct Second {
    Second() {
        if (program_invocation_name && program_invocation_short_name) printf("+2 ");
    }
    ~Second() { printf("-2 "); }
};
Second second __attribute__((init_priority(102)));
__attribute__((constructor(103))) static void fourth() { printf("+4 "); }
__attribute__((constructor)) static void sixth() { printf("+6 "); }
__attribute__((destructor(104))) static void done() { puts("done"); }
