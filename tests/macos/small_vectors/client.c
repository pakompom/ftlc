#include "calls.h"

static Pixel swap_rb(Pixel p) { return p.zyxw; }

int main(void) {
    // Both sides return a four-byte pixel in four widened SIMD lanes.
    RGB rgb = {17, 128, 203};
    Byte a = {245};
    Pixel p = paint(swap_rb, rgb, a);
    if (p.x != 203 || p.y != 135 || p.z != 17 || alpha(p)[0] != 245) return 1;
    RGB c = channels(p);
    if (c.x != 203 || c.y != 135 || c.z != 17) return 2;

    Point start = {-1000, 900}, end = {-1100, 970};
    Delta delta = difference(end, start);
    if (delta[0] != -100 || delta[1] != 70) return 3;
    Point moved = move_point(start, delta);
    if (moved[0] != -1100 || moved[1] != 970) return 4;

    // Exhaust x0..x7. Each vector below occupies four bytes on the stack.
    Coord y = {-500};
    if (spill(1, 2, 3, 4, 5, 6, 7, 8, a, delta, y, 9)[0] != -206) return 5;
    // Returning integer bits through s0 must never do FP arithmetic.
    Word bits = {0x7f800012u};
    if (flip(bits)[0] != 0x7f800013u) return 6;
    return 0;
}
