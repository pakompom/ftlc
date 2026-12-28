#include "item.h"
int numbers::twice(int n) { return n * 2; }
const Item* first() { return &Item::first; }
int other() { return numbers::twice(1) * Item(Box{}); }
