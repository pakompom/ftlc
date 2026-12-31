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

// Native object output adds Darwin's C symbol prefix. Clang expects it in the label.
#if defined(__APPLE__) && !defined(__FTLC__)
#define PS_ALIAS(name) asm("_" name)
#else
#define PS_ALIAS(name) asm(name)
#endif
