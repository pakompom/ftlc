#include <stdio.h>
int main(void) {
#ifdef __cplusplus
    puts("C++");
#else
    puts("C");
#endif
}
