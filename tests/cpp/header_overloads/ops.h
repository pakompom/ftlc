#pragma once
namespace calc {
struct Item {};
// Recursion triggers lookup before this unit's second overload is declared.
static int next(long n) { return n ? next(n - 1) : 10; }
static int next(Item) { static int n; return ++n; }
}
