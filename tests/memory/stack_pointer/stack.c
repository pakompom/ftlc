#include <stdint.h>

int main(void) {
    volatile unsigned char frame[256];
    uintptr_t sp;
    void *same;
    __asm__("mov %0, sp" : "=r"(sp));
    __asm__ volatile("mov %x[result], sp" : [result] "=r"(same));
    frame[0] = 123;
    return sp != (uintptr_t)same || (sp & 15) || (uintptr_t)frame - sp > 1024 || frame[0] != 123;
}
