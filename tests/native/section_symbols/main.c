#include <stdio.h>

extern int a, b, *p;
int rows_ok(void);
int main(void) {
    if (p != &b || !rows_ok()) return 1;
    printf("%d", a + *p);
}
