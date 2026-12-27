#include <cstdio>
int calls, drops;
int* volatile saved;
int main() {
    int* p = new int(42);
    saved = p;
    delete p;
    saved = new int[2]{3, 5};
    int n = saved[1];
    delete[] saved;
    std::printf("%d %d %d", calls, drops, n);
}
