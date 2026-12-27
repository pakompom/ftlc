#include <string.h>
volatile int seen;
size_t strlen(const char *s) { seen = 41; return 0; }
int main(void) { strlen("abc"); return seen != 41; }
