// A callback between objects runs between their destructors, even if a
// destructor registers a new object and callback while unwinding.
#include <cstdio>
#include <cstdlib>
int between();
struct Item {
    int id;
    Item(int n) : id(n) { printf("+%d ", n); }
    ~Item() {
        printf("-%d ", id);
        if (id == 2) {
            static Item late(3);
            atexit([] { printf("late "); });
        }
    }
};
Item first(1), second(between());
int main() { atexit([] { printf("top "); }); }
