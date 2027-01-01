#include <typeinfo>

struct Base { virtual ~Base() = default; };
template<int I> struct Derived : Base {};
struct Both : Derived<0>, Derived<1> {};

__attribute__((noinline))
const std::type_info& identify(Base* p) { return typeid(*p); }

int main() {
    Both both;
    Derived<2> a;
    Derived<3> b;
    Derived<4> c;
    Derived<5> d;
    Derived<6> e;
    Base* objects[] = {static_cast<Derived<0>*>(&both), static_cast<Derived<1>*>(&both),
                       &a, &b, &c, &d, &e};
    const std::type_info* types[] = {&typeid(Both), &typeid(Both), &typeid(Derived<2>),
                                     &typeid(Derived<3>), &typeid(Derived<4>),
                                     &typeid(Derived<5>), &typeid(Derived<6>)};
    for (int i = 0; i < 7; ++i)
        if (identify(objects[i]) != *types[i]) return 1;
    try {
        identify(nullptr);
        return 2;
    } catch (const std::bad_typeid&) {}
}
