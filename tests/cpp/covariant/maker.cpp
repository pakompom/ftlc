#include "view.h"
struct L { int left; };
struct D : L, R {};
struct Maker : Factory, Other {
    D d;
    int calls = 0;
    D* get(bool ok) override { ++calls; return ok ? &d : nullptr; }
    D& ref() override { return d; }
    virtual int count() { return calls; }
};
__attribute__((noinline)) bool direct(Maker* m) {
    return m->get(true) == &m->d && &m->ref() == &m->d && m->count() == 4;
}
int main() {
    Maker m;
    if (!check(&m, &m, &m.d)) return 1;
    return !direct(&m);
}
