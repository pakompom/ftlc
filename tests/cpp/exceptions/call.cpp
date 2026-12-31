#include "api.hpp"
// Only the catch handler mentions Failure. Its destructor still needs
// this translation unit's private helper when building the cleanup table.
static void release(int* p) { delete p; }
struct Failure {
    int* data;
    ~Failure() { release(data); }
};

int main(int argc, char**) {
    try { maybe(-argc); }
    catch (const Failure&) { return 2; }
    catch (int n) { return n != 13; }
    return 3;
}
