#include <cstdio>

// An assignment evaluates its right operand first, even if the left one is a
// temporary. Each case runs once for every step that can throw, and only the
// objects that exist at that point may be destroyed.
int step, limit;
void tick(const char* what) {
    std::printf("%s ", what);
    if (++step == limit) throw step;
}

struct Right {
    int id;
    Right(int i) : id(i) { tick("R"); }
    Right(Right&& o) : id(o.id) { tick("move"); }
    ~Right() { std::printf("~R%d ", id); }
};
struct Left {
    int id;
    Left(int i) : id(i) { tick("L"); }
    Left(const Left& o) : id(o.id) { tick("copy"); }
    virtual ~Left() { std::printf("~L%d ", id); }
    Left& operator=(const Left&) { tick("="); return *this; }
    Left& operator=(Right&&) { tick("=R"); return *this; }
    Left& operator+=(Right&&) { tick("+="); return *this; }
    virtual Left& operator-=(Right&&) { tick("-="); return *this; }
    Left operator|=(Right) { tick("|="); return Left(9); }
    template<class T> Left& operator&=(T&&) { tick("&="); return *this; }
};
void operator*=(Left&&, Right&&) { tick("*="); }

Right right(int i) { tick("right"); return Right(i); }
Left left(int i) { tick("left"); return Left(i); }
Left& ref(Left& x) { tick("ref"); return x; }

template<class Test> void run(const char* name, Test test) {
    std::printf("%s\n", name);
    for (limit = 1;; ++limit) {
        step = 0;
        try {
            test();
            std::puts(" done");
            return;
        } catch (int) { std::puts(" caught"); }
    }
}

int main() {
    Left x(1);
    std::puts("");
    run("operator", [] { left(3) += right(4); });
    run("free operator", [] { Left(3) *= right(4); });
    run("free operator by name", [] { operator*=(Left(3), right(4)); });
    run("virtual operator", [] { Left(3) -= right(4); });
    run("member template", [] { Left(3) &= right(4); });
    run("result by value", [] { (Left(3) |= right(4)) |= right(5); });
    run("move assignment", [] { Left(3) = right(4); });
    run("copy assignment", [] { left(3) = left(4); });
    run("nested", [&] { ref(x) = left(3) = right(4); });
    run("conditional", [&] { (limit & 1 ? left(3) : Left(5)) += Right(4); });
}
