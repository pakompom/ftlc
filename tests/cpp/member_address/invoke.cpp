#include "item.h"
int invoke(Method f) { return (Item<int>{}.*f)(); }
