#include <stdio.h>
int adjust(int x) { return x + 1; }
int price(int), stable(int);
int main(void) {
    int a = stable(1), b = stable(4);
    printf("%d %d %d\n", a, b, price(5));
}
