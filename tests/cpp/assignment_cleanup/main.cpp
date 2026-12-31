#include <cstdlib>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <vector>

// Throw at each step of the expression, then run it once without throwing.
// Check that destructors run in reverse order for objects that exist.
const char* const* expected;
const char* const* end;
int remaining, depth;
const void* live[8];

void tick(const char* event) {
    if (expected == end || std::strcmp(event, *expected++)) std::abort();
    if (!--remaining) throw 1;
}
void construct(const void* object, const char* event) {
    tick(event);
    live[depth++] = object;
}
void destroy(const void* object) {
    if (remaining && expected != end) std::abort();
    if (!depth || live[--depth] != object) std::abort();
}

struct Right {
    Right(int i) { construct(this, i == 4 ? "R4" : "R5"); }
    Right(Right&&) { construct(this, "move"); }
    ~Right() { destroy(this); }
};
struct Left {
    explicit Left(const char* label = "L") { construct(this, label); }
    Left(const Left&) { construct(this, "copy"); }
    virtual ~Left() { destroy(this); }
    Left& operator=(const Left&) { tick("="); return *this; }
    Left& operator=(Right&&) { tick("=R"); return *this; }
    Left& operator+=(Right&&) { tick("+="); return *this; }
    virtual Left& operator-=(Right&&) { tick("-="); return *this; }
    Left operator|=(Right) { tick("|="); return Left("result"); }
    template<class T> Left& operator&=(T&&) { tick("&="); return *this; }
};
void operator*=(Left&&, Right&&) { tick("*="); }

Right right(int i) { tick("right"); return Right(i); }
Left left(const char* label = "L") { tick("left"); return Left(label); }
Left& ref(Left& x) { tick("ref"); return x; }
template<class T> T& at(T& x, const Left&) { return x; }

// The compiler generates operator= for these classes.
struct One { Left a; };
struct Two {
    Left a, b;
    Two(const char* first, const char* second) : a(first), b(second) {}
};
struct Array {
    Left a[2];
    Array(const char* first, const char* second) : a{Left(first), Left(second)} {}
};
struct Derived : Two {
    int n = 0;
    using Two::Two;
};
struct Source {
    operator Two() const { tick("convert"); return Two("R1", "R2"); }
};

template<class Test> void run(std::initializer_list<const char*> steps, Test test) {
    for (int n = 1; n <= int(steps.size()) + 1; ++n) {
        expected = steps.begin();
        end = steps.end();
        remaining = n;
        try {
            test();
            if (expected != end || !remaining) std::abort();
        } catch (int) {
            if (remaining) std::abort();
        }
        if (depth) std::abort();
    }
}

// Libraries differ in how often they copy a braced list. Throw at each
// constructor and check that every object is destroyed once.
struct Counted {
    inline static int alive, left;
    Counted() { add(); }
    Counted(const Counted&) { add(); }
    ~Counted() { --alive; }
    Counted& operator=(const Counted&) { return *this; }
    static void add() { if (!--left) throw 1; ++alive; }
};
std::vector<Counted>& at(std::vector<Counted>& x, const Counted&) { return x; }

void run_list() {
    bool done = false;
    for (int n = 1; !done; ++n) {
        Counted::left = n;
        try {
            std::vector<Counted> x;
            at(x, Counted()) = {Counted(), Counted()};
            done = true;
        } catch (int) {}
        if (Counted::alive) std::abort();
    }
}

int main() {
    run_list();
    run({"right", "R4", "left", "L", "+="}, [] { left() += right(4); });
    run({"R4", "L", "+="}, [] { Left() += {4}; });
    run({"R4", "L", "=R"}, [] { Left() = 4; });
    run({"L", "right", "R4", "+="}, [] { Left().operator+=(right(4)); });
    run({"right", "R4", "L", "*="}, [] { Left() *= right(4); });
    run({"L", "right", "R4", "*="}, [] { operator*=(Left(), right(4)); });
    run({"right", "R4", "L", "-="}, [] { Left() -= right(4); });
    run({"right", "R4", "L", "&="}, [] { Left() &= right(4); });
    run({"right", "R5", "right", "R4", "L", "|=", "result", "|=", "result"},
        [] { (Left() |= right(4)) |= right(5); });
    run({"right", "R4", "L", "=R"}, [] { Left() = right(4); });
    run({"left", "src", "left", "dst", "="}, [] { left("dst") = left("src"); });
    run({"L", "right", "R4", "left", "L", "=R", "ref", "="}, [] { Left x; ref(x) = left() = right(4); });

    // A generated operator= calls the operator of each member. A throw in one
    // of these calls has to destroy the temporaries of both operands.
    run({"R", "L", "="}, [] { One{Left("L")} = One{Left("R")}; });
    run({"R1", "R2", "L1", "L2", "=", "="}, [] { Two("L1", "L2") = Two("R1", "R2"); });
    run({"R1", "R2", "L1", "L2", "=", "="}, [] { Array("L1", "L2") = Array("R1", "R2"); });
    run({"R1", "R2", "L1", "L2", "=", "="}, [] { Derived("L1", "L2") = Derived("R1", "R2"); });
    run({"convert", "R1", "R2", "L1", "L2", "=", "="}, [] { Two("L1", "L2") = Source(); });
    run({"x1", "x2", "R1", "R2", "L", "=", "="}, [] { Two x("x1", "x2"); at(x, Left()) = Two("R1", "R2"); });

    // A container copies its elements after evaluating both operands.
    run({"from", "to", "R", "L", "="}, [] {
        std::vector<Left> from, to;
        from.emplace_back("from");
        to.emplace_back("to");
        at(to, Left()) = at(from, Left("R"));
    });
    // The callable is evaluated before the std::function.
    run({"R", "L"}, [] {
        std::function<int()> f;
        at(f, Left()) = [n = (Left("R"), 1)] { return n; };
    });

    for (bool b : {true, false})
        run({"R4", "left", b ? "A" : "B", "+="}, [b] { (b ? left("A") : left("B")) += Right(4); });
}
