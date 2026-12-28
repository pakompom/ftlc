#include "api.h"

Large callback(Large a, Point p, Mixed m) {
    a.a += (long)p.x;
    a.b += (long)p.y;
    a.c += (long)m.x + m.y;
    return a;
}
