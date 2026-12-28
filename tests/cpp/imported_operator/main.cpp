#include "item.h"
int first();
int main() { return first() || !(Item{1} == Item{1}) || !(Local{} == Local{}) || !(other::Tag{} == other::Tag{}); }
