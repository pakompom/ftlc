#include "item.h"
int numbers::twice(int n) { return n * 2; }
// An unrelated weak definition must not defer an inherited inline definition.
__attribute__((weak)) int value() { return 7; }
const Item* first();
int other();
int main() {
    return first() != &Item::first || other() != numbers::twice(value()) || 3 * Item(Box{}) != 21;
}
