#include <cstdio>
int main(int argc, char **argv) {
    int n = 0;
    return std::scanf(argv[0], &n) != 5 || std::printf(argv[0], n) != 42;
}
