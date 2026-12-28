#include "item.h"
const Item* first();
int other();
int main() {
    return first() != &Item::first || other() != 14 || 3 * Item(Box{}) != 21;
}
