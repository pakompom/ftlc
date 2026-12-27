// A constructor accepting Base cannot make the reverse conversion
// compete with slicing. Put Base second to test the subobject offset.
#include <type_traits>
struct Base { int value; };
struct Before { int skip; };
int conversions;
struct Derived : Before, Base {
    Derived() : Before{8}, Base{17} {}
    Derived(Base v) : Before{4}, Base{v} { ++conversions; }
    ~Derived() {}
};
auto choose(Base* b) { return b ? *b : Derived{}; }
auto reverse(bool b) { return b ? Derived{} : Base{21}; }
static_assert(std::is_same_v<decltype(choose(nullptr)), Base>);
static_assert(std::is_same_v<decltype(reverse(true)), Base>);
int main() {
    Base b{41};
    return choose(&b).value != 41 || choose(nullptr).value != 17 ||
           reverse(true).value != 17 || reverse(false).value != 21 || conversions;
}
