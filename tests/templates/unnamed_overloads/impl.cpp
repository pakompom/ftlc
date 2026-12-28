template<class T> static int f(T x) { return x; }
namespace {
template<class T> static int f(T x, int y) { return x + y; }
}
int other() { return f(4) + f(5, 6); }
