#include <cstdio>
#include <string>
#include <vector>

// Fail at every possible call in turn, and print which values are destroyed
// on the way out. Calls that share the end of a cleanup differ in its start.
static int calls, limit;
[[gnu::noinline]] void step() { if (++calls == limit) throw calls; }

struct Value {
    int id;
    explicit Value(int i) : id(i) { step(); std::printf("+%d ", id); }
    Value(const Value& x) : id(x.id + 100) { step(); std::printf("+%d ", id); }
    Value(Value&& x) noexcept : id(x.id) { x.id = 0; }
    ~Value() { if (id) std::printf("-%d ", id); }
};

// This destructor runs a handler of its own while an exception is pending.
struct Guard {
    int id;
    ~Guard() {
        try { throw id; } catch (int x) { std::printf("~%d ", x); }
    }
};

[[gnu::noinline]] Value sum(const Value& a, Value b) { step(); return Value(a.id + b.id); }
[[gnu::noinline]] bool odd(const Value& a) { step(); return a.id & 1; }

[[gnu::noinline]] int nested(int n) {
    Value a(1);
    Guard g{50};
    int total = 0;
    for (int i = 0; i < n; ++i) {
        Value b(2 + i);
        try {
            Value c(10);
            total += sum(a, Value(20)).id + (odd(b) ? sum(b, c).id : Value(30).id);
            if (i == 1) continue;
            Guard h{60};
            total += sum(sum(a, b), sum(b, c)).id;
        } catch (int x) {
            Value d(40);
            std::printf("[%d] ", x);
            if (x % 3 == 0) throw;
            step();
        }
        total += b.id;
    }
    Value last[2] = {Value(70), Value(71)};
    step();
    return total + last[1].id;
}

int main() {
    for (limit = 1; limit < 48; ++limit) {
        calls = 0;
        try { std::printf("= %d", nested(3)); }
        catch (int x) { std::printf("! %d", x); }
        std::printf("\n");
    }
}
