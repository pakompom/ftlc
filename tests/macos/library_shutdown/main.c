#include <stdlib.h>
void start(void);
int main(int argc, char **argv) {
    start();
    if (argc > 1) _Exit(7);
    return 7;
}
