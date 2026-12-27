#include <stdio.h>
#include <stdlib.h>
static void finish(void) { fputs("done", stdout); }
void start(void) { fputs("start ", stdout); atexit(finish); }
