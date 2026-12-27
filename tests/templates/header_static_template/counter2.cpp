#include "counters.h"
bool first();
int main() { return !first() || local(1) != 1 || shared(1) != 2; }
