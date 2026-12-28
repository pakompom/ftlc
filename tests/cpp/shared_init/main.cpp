#include "value.h"
int* other();
int main() {
    return other() != &Shared::value || Shared::value != 42 || builds != 1 || drops != 1;
}
