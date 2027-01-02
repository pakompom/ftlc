#include <cstring>
#include <stdexcept>

extern int seen;
void cleanup() noexcept;

struct Guard {
    ~Guard() { cleanup(); }
};

void fail() {
    Guard g;
    throw std::runtime_error("outer");
}

int main() {
    try {
        fail();
    } catch (const std::runtime_error& e) {
        return seen != 2 || std::strcmp(e.what(), "outer");
    }
    return 2;
}
