#include "os/macos/branches.h"

using namespace Ftl;
[[noreturn]] void Ftl::fatal(const char*) { std::abort(); }

// Keep the real arm64 branch range without writing a large executable.
// Only the pages containing branch sites and relays need backing storage.
template <class T> struct Cursor {
    using value_type = T;
    usize pos = 0;
    usize size() const { return pos; }
    void resize(usize n) { pos = n; }
};

template <class T> int exercise() {
    Backend::DarwinBranches branches;
    Cursor<T> text;
    for (int i = 0; i < 10; ++i) {
        branches.before(text, 32 << 20, 16);
        text.pos += (32 << 20) / sizeof(T);
    }
    const usize bytes = text.size() * sizeof(T);
    auto* code = new u32[bytes / 4];
    auto target = [&](u32 at) {
        u32 word = code[at / 4];
        return at + (i32(word << 6) >> 4);
    };
    auto check = [&](u32 from, u32 to, bool call) {
        code[from / 4] = call ? A64::bl(0) : A64::b(0);
        branches.patch(code, from, to);
        if (code[from / 4] >> 31 != call) return false;
        u32 at = target(from);
        for (int i = 0; at != to && i < 4; ++i) {
            if (at >= bytes || code[at / 4] >> 26 != 5) return false;
            at = target(at);
        }
        return at == to;
    };
    u32 far = u32(bytes - 4), reach = 128 << 20;
    if (!check(0, far, true) || !check(4, far, false) || target(0) != target(4)) return 1;
    if (!check(far, 0, true) || !check(far - 4, 0, false)) return 2;
    if (!check(8, reach + 4, true) || target(8) != reach + 4) return 3;
    if (!check(12, reach + 12, true) || target(12) == reach + 12) return 4;
    if (!check(reach, 0, true) || target(reach) != 0) return 5;
    delete[] code;
    return 0;
}

int main() {
    // The native linker appends bytes and the assembler appends words.
    if (int rc = exercise<u8>()) return rc;
    return exercise<u32>();
}
