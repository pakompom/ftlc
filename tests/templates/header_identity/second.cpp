#include "outer.h"
bool first();
int main() { return !first() || ++local != 1 || tick<Tag>() != 1 || tick<int>() != 2 || Reader::read(7.5) != 7; }
