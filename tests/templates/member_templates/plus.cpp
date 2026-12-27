// Both files instantiate their first callback with the same type but
// different targets. Only the two plus specializations share a counter.
#include "adapter.h"
int first() { Widget w; return make<&Widget::plus>(&w); }
