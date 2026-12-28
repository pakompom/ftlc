#include "value.h"
int* other();
int main() {
    return other() != &Shared::value || Shared::value != 42 || Shared::second != 11 || builds != 2 || drops != 2;
}
