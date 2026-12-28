#include "api.h"

int main(void) {
    Tiny t = {{1, 2, 3}};
    Mixed m = host_mix((Mixed){1.5, 7}, t);
    if (m.x != 2.5 || m.y != 12) return 1;
    Point p = host_point((Point){3.5, 4}, m);
    if (p.x != 6 || p.y != 16) return 2;
    Large a = {1, 2, 3};
    Large b = host_call(callback, a, p, m);
    if (a.a != 1 || b.a != 7 || b.b != 18 || b.c != 17) return 3;
    if (host_spill(1, 2, 3, 4, 5, (Pair){6, 7}, 8, t) != 62) return 4;
    if (!host_align(1, (Aligned){2, 3}, 4, 5, 6, 7, 8, 9, 10, (Vec3){11, 12, 13}, 14)) return 5;
    return 0;
}
