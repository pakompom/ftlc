#include "owners.h"
bool two() {
    return step(2) && shared<1>() == 2 && local<1>() == 1
        && invoke<&Foo::pick<2>>() == 2;
}
