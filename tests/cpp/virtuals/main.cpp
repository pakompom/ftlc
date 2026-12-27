#include "base.hpp"
int main() {
    Base *p = make();
    Other *q = dynamic_cast<Other *>(p);
    if (!q || p->get() != 7 || q->times(5) != 35 || dynamic_cast<void *>(q) != p) return 1;
    delete p;
}
