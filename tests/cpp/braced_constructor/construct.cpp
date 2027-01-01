struct Value {
    int n;
    Value(int v) : n(v) {}
    Value(const Value& v, int extra = 2) : n(v.n + extra) {}
    Value(Value&& v, int extra = 3) : n(v.n + extra) {}
    operator int() const { return n + 10; }
};

struct Box {
    int n;
    explicit Box(Value v) : n(v.n) {}
    Box(const Box& b, int extra = 4) : n(b.n + extra) {}
};

int main() {
    Value v(1);
    Value copy({v});
    Value moved({static_cast<Value&&>(v)});
    Box box({7});
    return copy.n != 3 || moved.n != 4 || box.n != 7;
}
