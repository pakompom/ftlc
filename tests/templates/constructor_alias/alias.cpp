template<int> struct Box {
    using Result = int;
    Box();
    int value;
};
using Slot = Box<1>;
template<> Slot::Box() : value(17) {}
template<int N> using Item = Box<N>;
template<> inline Item<2>::Box() : value(23) {}

// This has the same prefix as a constructor up to the opening parenthesis.
inline Item<2>::Result (read_item)() { return Item<2>().value; }

// An abstract class can be constructed as a base subobject. Misreading
// the alias as an object declaration used to diagnose an invalid new.
template<class T> struct Base {
    Base();
    virtual int read() const = 0;
    T value;
};
typedef Base<int> Parent;
template<> inline Parent::Base() : value(42) {}
struct Child : Parent {
    int read() const override { return value; }
};

int main() { return Slot().value != 17 || read_item() != 23 || Child().read() != 42; }
