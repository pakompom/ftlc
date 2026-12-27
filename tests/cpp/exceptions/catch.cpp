#include "error.hpp"
int main() {
    int before = -1;
    try { try { fail(); } catch (...) { throw; } }
    catch (const Error& e) {
        if (e.code != 41) return 1;
        before = cleaned;
    }
    return before < 0 || cleaned != before + 1;
}
