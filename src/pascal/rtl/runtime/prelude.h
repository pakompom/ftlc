#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cerrno>
#include <ctime>
#include <limits>
#include <new>
#include <initializer_list>
#include <type_traits>
#include <exception>
#include <stdexcept>
#include <mutex>

// Keep the identifier visible to library selection before preprocessing.
// Clang expects the Darwin C symbol prefix in the label.
#if defined(__APPLE__) && !defined(__FTLC__)
#define PS_ALIAS(name) asm("_" #name)
#else
#define PS_ALIAS(name) asm(#name)
#endif

[[noreturn, gnu::cold]] void ps_access_violation();
template<class T> [[gnu::always_inline]] inline T* ps_nonnull(T* p, bool access = true) {
#if defined(PS_CHECK_NIL)
    if (!p && access) [[unlikely]] ps_access_violation();
#endif
    return p;
}
