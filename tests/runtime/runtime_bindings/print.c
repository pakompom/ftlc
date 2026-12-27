#include <stdio.h>
extern int value(void);
int main(void) {
    char text[32];
    int n = snprintf(text, sizeof text, "item %04d", value());
    return n != 9 || printf("%s (%d)\n", text, n) < 0;
}
