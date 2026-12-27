struct L { int left; };
struct R { int right; };
struct D : L, R {};
struct Base { virtual constexpr R* get(bool) = 0; virtual constexpr R& ref() = 0; };
struct Derived : Base {
    D d{{7}, {41}};
    constexpr D* get(bool yes) override { return yes ? &d : nullptr; }
    constexpr D& ref() override { return d; }
};
constexpr int inc(int n) { return n + 1; }
constexpr bool run(Base& obj, int (*f)(int)) {
    return !obj.get(false) && f(obj.get(true)->right) == 42 && obj.ref().right == 41;
}
constexpr bool test() { Derived d; return run(d, inc); }
static_assert(test());
int main() { return !test(); }
