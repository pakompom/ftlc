#include "tags.h"
bool first();
int main() {
    return !first() || tick<decltype(shared)>() != 2 || tick<decltype(local)>() != 1 || tick<decltype(Tags::member)>() != 2;
}
