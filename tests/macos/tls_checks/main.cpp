int step(int);

extern "C" __attribute__((noinline)) int gather(int k) {
    int a = step(k);
    int b = step(k + 1);
    int c = step(k + 2);
    return a + b + c;
}

int main() {
    for (int k = 0; k >= -2; --k) {
        try { gather(k); return 1; }
        catch (int n) { if (n != 7) return 2; }
    }
    return gather(3) != 12;
}
