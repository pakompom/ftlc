struct Point {
    float x, y;
    Point(float a, float b) : x(a), y(b) {}
};
template<int N> struct Box {
    using Number = int;
    static constexpr int value = N;
};
int square(int x) { return x * x; }
Point map(int (*fn)(int), float y) { return Point(fn(2), y); }
int main() {
    int a = 3;
    Point p(float(square(a) + 1), float(square(a)));
    Point q(float((a << 1) & 7), float((a + 1)));
    Box<7> box;
    int v(decltype(box)::value);
    Point r(float(a), decltype(box)::value);
    Point s(float(a), Box<8>::value);
    // A qualified type still introduces a parameter.
    int square(decltype(box)::Number);
    Point map(int (*fn)(int), float y);
    Point map(int (*fn)(int), float ((y)));
    if (square(v) != 49 || r.y != 7 || s.y != 8) return 1;
    return p.x != 10 || p.y != 9 || q.x != 6 || q.y != 4 || map(square, 5).x != 4;
}
