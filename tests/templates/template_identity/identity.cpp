// A preceding lambda must not change the identity of shared()'s tag.
int unrelated() { return [] { return 0; }(); }
#include "apply.h"
bool left(), right();
int left_count(), right_count();
int main() {
    if (!left() || !right()) return 1;
    return left_count() != 1 || right_count() != 2 || shared() != 3;
}
