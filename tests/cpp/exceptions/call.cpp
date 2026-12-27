#include "api.hpp"
int main(int argc, char**) {
    try { maybe(-argc); }
    catch (int n) { return n != 13; }
    return 3;
}
