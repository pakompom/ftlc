#include "calls.h"

Pixel paint(Pixel (*transform)(Pixel), RGB color, Byte a) {
    Pixel p = {color[0], color[1], color[2], a[0]};
    p = transform(p);
    p[1] += 7;
    return p;
}

RGB channels(Pixel p) { return p.xyz; }
Byte alpha(Pixel p) { return (Byte){p.w}; }
Delta difference(Point a, Point b) { return __builtin_convertvector(a - b, Delta); }
Point move_point(Point p, Delta d) { return p + __builtin_convertvector(d, Point); }
Word flip(Word x) { return x ^ 1u; }

Coord spill(int a, int b, int c, int d, int e, int f, int g, int h,
            Byte x, Delta y, Coord z, int tail) {
    return (Coord){x[0] + y[0] + 2 * y[1] + z[0] + tail};
}
