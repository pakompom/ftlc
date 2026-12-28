#include "item.h"
int numbers::twice(int n) { return n * 2; }
const Item* first();
int other();
int main() {
    return first() != &Item::first || other() != numbers::twice(7) || 3 * Item(Box{}) != 21;
}
