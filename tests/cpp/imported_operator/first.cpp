#define FIRST
#include "item.h"
int first() { return Item{1} == Item{2} || !(Local{} == Local{}); }
