template<class T>
__attribute__((noinline))
int choose(int n, const T* a, const T* b, const T* c) {
    const T* x = n & 1 ? a : b;
    int sum = *x + *c;
    const T* y = n & 2 ? c : x;
    const T* z = n & 4 ? c : y;
    return sum + *(n & 8 ? c : z);
}

int main() {
    volatile int n = 1;
    short a = -3, c = 2;
    int i = 1, j = 2;
    return choose<short>(n, &a, nullptr, &c) != -4
        || choose<int>(n, &i, nullptr, &j) != 4;
}
