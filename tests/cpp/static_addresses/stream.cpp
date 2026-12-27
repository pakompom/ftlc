#include <iostream>
int add(int n) { return n + 1; }
struct Handler {
    int (*fn)(int);
    constexpr Handler() : fn(add) {}
};
int main() {
    std::cerr << "hello\n";
    static Handler h;
    return h.fn != add || h.fn(41) != 42;
}
