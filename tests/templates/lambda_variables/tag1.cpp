auto unrelated = [] {};
#include "tags.h"
bool first() {
    return tick<decltype(shared)>() == 1 && tick<decltype(local)>() == 1 && tick<decltype(Tags::member)>() == 1;
}
