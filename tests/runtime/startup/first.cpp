#include <cstdio>
struct Item {
    int id;
    Item(int n) : id(n) { printf("+%d ", n); }
    ~Item() { printf("-%d ", id); }
};
Item third __attribute__((init_priority(103))) (3);
Item first __attribute__((init_priority(101))) (1);
Item last(5);
int main(int argc, char **argv) {
    printf("main ");
    return argc != 1 || !argv[0] || argv[1] != nullptr;
}
