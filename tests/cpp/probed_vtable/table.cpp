// make_unique probes the implicit constructor before instantiating it.
// Both overloads in the cached table must still have real definitions.
#include <array>
#include <memory>
namespace {
struct Callback {
    virtual int run(int i) { return i+2; }
    virtual int run(int i, int j) { return run(i)+j; }
};
}
struct Owner { std::array<Callback,4> handlers; };
int run(Callback* p) { return p->run(18,22); }
int main() { auto p = std::make_unique<Owner>(); return run(&p->handlers[1]) != 42; }
