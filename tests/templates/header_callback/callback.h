#pragma once
static int get() { return 0; }
template<auto F> int call() { static int n; return F() + ++n; }

// Deduction should see just this file's tick, even on a repeated read.
static int tick() { static int n; return ++n; }
template<class F> int invoke(F f) { return f(); }
