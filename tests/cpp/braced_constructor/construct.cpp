struct Value {
    int n;
    Value(int v) : n(v) {}
    Value(const Value& v, int extra = 2) : n(v.n + extra) {}
    Value(Value&& v, int extra = 3) : n(v.n + extra) {}
    operator int() const { return n + 10; }
};

struct Derived : Value {
    Derived() : Value(1) {}
};

struct Box {
    int n;
    explicit Box(Value v) : n(v.n) {}
    Box(const Box& b, int extra = 4) : n(b.n + extra) {}
};

struct ImplicitBox {
    ImplicitBox(Value) {}
    ImplicitBox(const ImplicitBox&, int = 4) {}
};

template<class T> concept FromList = requires { T({7}); };
static_assert(FromList<Box>);
static_assert(!FromList<ImplicitBox>); // Both constructors require a user-defined conversion.

int main() {
    Value v(1);
    Value copy({v});
    Value moved({static_cast<Value&&>(v)});
    Derived d;
    Value sliced({d});
    Box box({7});
    return copy.n != 3 || moved.n != 4 || sliced.n != 3 || box.n != 7;
}
