#include "key.h"
bool matches(Key);
int main() { return !matches(Key{7}) || !(Key{3} != Key{7}); }
