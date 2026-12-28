// Large overload sets use the class filter before checking deleted and
// rewritten operators. Keep both matching and unrelated candidates.
#define PAIR(I) struct E##I {}; bool operator==(E##I, E##I); \
                bool operator!=(E##I, E##I); void operator|(E##I, E##I) = delete;
PAIR(0) PAIR(1) PAIR(2) PAIR(3) PAIR(4) PAIR(5) PAIR(6) PAIR(7)
PAIR(8) PAIR(9) PAIR(10) PAIR(11) PAIR(12) PAIR(13) PAIR(14) PAIR(15)

enum Flag { first = 1, second = 2 };
template<class T> concept CanOr = requires(T a) { a | a; };
static_assert(CanOr<Flag> && !CanOr<E15>);
struct Base { int n; };
struct Derived : Base {};
bool operator==(const Base& b, int i) { return b.n == i; }

struct Number { operator int() const { return 3; } };
struct Wrapper { Wrapper(Number) {} };
int operator+(Number&, int) { return 10; }
int operator+(Wrapper, long) { return 20; }
int operator-(Number, int) { return 13; }
int operator-(Number, long) = delete;

int main() {
    Derived x{{3}};
    if ((first | second) != 3 || !(3 == x) || !(4 != x)) return 1;
    // The rvalue cannot bind to Number&, so built-in addition wins.
    Number n;
    return n + 2 != 10 || Number{} + 2 != 5 || n - 2 != 13;
}
