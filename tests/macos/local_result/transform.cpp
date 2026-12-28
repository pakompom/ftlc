struct Vec { float x, y, z; };
struct Basis { Vec u, v, w; };

inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline void project(Basis& out, const Basis& a, const Basis& b) {
    out.u = {dot(a.u, b.u), dot(a.u, b.v), dot(a.u, b.w)};
    out.v = {dot(a.v, b.u), dot(a.v, b.v), dot(a.v, b.w)};
    out.w = {dot(a.w, b.u), dot(a.w, b.v), dot(a.w, b.w)};
}

extern "C" __attribute__((noinline)) void rotate(Basis& a, const Basis& b) {
    Basis result;
    project(result, a, b);
    a = result;
}

int main() {
    Basis a = {{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
    Basis b = {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}};
    rotate(a, b);
    Basis c;
    project(c, a, b); // Keep the helper out of the single-call-site rule.
    return a.u.x != 2 || a.v.y != 6 || a.w.z != 7 || c.u.x != 3 || c.v.y != 4 || c.w.z != 8;
}
