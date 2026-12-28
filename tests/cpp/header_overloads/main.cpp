#include "ops.h"
int left();
extern "C" int check(int, int);
int main() { return check(left(), next(calc::Item{}) + calc::next(1)); }
