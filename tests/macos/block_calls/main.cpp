#include "calls.h"
#include <memory>

extern "C" int (^make_adder(int))(int);
extern "C" void release_adder(Unary);
extern "C" void retain_block(Unary);
extern "C" int invoke_saved();
extern "C" int check_dispatch();

static int calls;
template<class R> auto next_block(R (^b)(int)) {
    ++calls;
    return b;
}

static void send(std::weak_ptr<int>& weak, bool first) {
    auto owner = std::make_shared<int>(30);
    weak = owner;
    __block auto counter = std::make_unique<int>(1);
    Unary inner = first ? ^(int x) { return x + *owner; } : ^(int x) { return x - *owner; };
    retain_block(^(int x) { return inner(x) + *counter; });
    // The original variable must observe the cell promoted by Block_copy.
    *counter += 6;
}

int main() {
    int (^b)(int) = make_adder(7);
    int a = apply(b), n = next_block(b)(3);
    release_adder(b);
    if (a != 12 || n != 10 || calls != 1 || apply(Unary(nullptr)) != -1) return 1;
    int& alias = a;
    Unary read = ^(int x) { return x + alias; };
    a = 37;
    if (apply(read) != 42) return 2;
    std::weak_ptr<int> weak;
    send(weak, true);
    if (weak.expired() || invoke_saved() != 42 || !weak.expired()) return 3;
    return check_dispatch();
}
