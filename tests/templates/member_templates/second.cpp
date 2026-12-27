#include "adapter.h"
int first();
int main() {
    Widget w;
    int x = make<static_cast<int (Widget::*)(int)>(&Widget::minus)>(&w);
    return x != 28 || first() != 42 || make<&Widget::plus>(&w) != 43;
}
