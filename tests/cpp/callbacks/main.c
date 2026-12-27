#include <errno.h>
#include <signal.h>
#include <stdio.h>
extern _Thread_local int state;
extern int (*read_state)(void);
int local(void);
void run(const char *);
int main(int argc, char **argv) {
    char buf[32];
    signal(SIGINT, SIG_IGN);
    snprintf(buf, sizeof buf, "%.2f", argc + 0.25);
    state = 11;
    errno = 41;
    run(buf);
    return state != 11 || errno != 41 || read_state != local;
}
