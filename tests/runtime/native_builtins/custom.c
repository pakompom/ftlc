#include <stdio.h>

float fabsf(float x) {
    puts("custom");
    return x < 0 ? -x : x;
}
