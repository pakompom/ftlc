#pragma once
static int get() { return 0; }
template<auto F> int call() { static int n; return F() + ++n; }
