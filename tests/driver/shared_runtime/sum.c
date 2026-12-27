#include <stdlib.h>
#include <stdio.h>
int *values, n;
int preferred(void);
int main(void) {
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += values[i];
    free(values);
    printf("%d %d %d\n", n, sum, preferred());
}
