#include "error.hpp"
int main() {
    int before = -1;
    try { try { fail(); } catch (...) { throw; } }
    catch (const Error& e) {
        if (e.code != 41) return 1;
        before = cleaned;
    }
    if (before < 0 || cleaned != before + 1) return 2;
    try { fail_pointer(); }
    catch (Error* e) { return !e || e->code != 41; }
    return 3;
}
