#include <cstdio>

struct Probe {
    int id;
    ~Probe() noexcept(false) {
        std::printf("%d ", id);
        if (id == 1) throw id;
    }
};

void run() {
    Probe local{1};
    // The exit callback cannot use local, even on a destructor exception.
    static Probe saved{2};
}

int main() {
    try { run(); }
    catch (int n) { return n != 1; }
    return 1;
}
