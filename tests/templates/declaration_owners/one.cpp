#include "owners.h"
bool one() {
    return step(1) && shared<1>() == 1 && local<1>() == 1
        && invoke<&Foo::pick<1>>() == 1;
}
