struct Point {
    float x, y;
    Point(float a, float b) : x(a), y(b) {}
};
int square(int x) { return x * x; }
Point map(int (*fn)(int), float y) { return Point(fn(2), y); }
int main() {
    int a = 3;
    Point p(float(square(a) + 1), float(square(a)));
    Point q(float((a << 1) & 7), float((a + 1)));
    // Both of these still declare functions.
    Point map(int (*fn)(int), float y);
    Point map(int (*fn)(int), float ((y)));
    return p.x != 10 || p.y != 9 || q.x != 6 || q.y != 4 || map(square, 5).x != 4;
}
