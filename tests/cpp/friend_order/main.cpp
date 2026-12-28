#include "key.h"
bool matches(Key);
int main() {
    return !matches(Key{7}) || !(Key{3} != Key{7}) || !(Derived{2} == Derived{2}) || Other{3} == Other{7};
}
