struct A {};
struct B {};
struct Either {
    operator A() const { return {}; }
    operator B() const { return {}; }
};

bool operator==(const char*, const A&) { return false; }
bool operator==(const char*, const B&) { return true; }
bool operator!=(const char*, const A&) { return true; }

// Only B has a reversible operator== at this point.
bool via_b(Either v) { return v == "x"; }

bool operator!=(const char*, const B&) { return false; }
struct Value {
    Value(const char*) {}
    operator A() const { return {}; }
    operator B() const { return {}; }
    bool operator==(const Value&) const { return true; }
};

// Both free operators now have matching != declarations. Resolving a
// call to operator!= would be ambiguous, but the member == is unique.
int main() {
    Value v("x");
    return !via_b({}) || !(v == "x") || ("x" == A{}) || !("x" == B{});
}
