namespace {
template<class T> static int f(T x, int y) { return x - y; }
}
template<class T> static int f(T x) { return x * 2; }
int other();
int main() {
    return f(4) != 8 || f<int>(5, 6) != -1 || other() != 15;
}
