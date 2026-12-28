#include "numbers.h"
struct Item {
    static const Item first;
    int value;
    inline int get() const;
    friend inline int operator*(int, Item);
};
inline constexpr Item Item::first = {7};
int Item::get() const { return value; }
int operator*(int n, Item item) { return n * item.get(); }

struct Box {
    inline Box();
    inline ~Box();
    inline explicit operator Item() const;
    Item item;
};
Box::Box() : item(Item::first) {}
Box::~Box() {}
Box::operator Item() const { return item; }
