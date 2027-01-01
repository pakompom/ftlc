# How Triac differs from GCC and Clang

Triac compiles ordinary C23 and C++23 as GCC and Clang do. The differences below are deliberate. A feature Triac
does not support gives one error (the few noted below throw at run time instead):

    error: Triac does not support <feature>

## Building

- The default build optimizes all inputs together. See [incremental builds](command-line.md#incremental-builds)
  for per-file machine code, [library inputs](command-line.md#libraries) for link options
  and [shared libraries](shared-libraries.md) for runtime loading.
- A missing system header (`<sys/...>`, `<linux/...>` ...) is read as empty and `__has_include` gives 0.
  On Linux it gives 1 for the kernel and glibc headers Triac provides, including `<linux/input.h>`,
  `<linux/netlink.h>` and `<sys/xattr.h>`.
- `-f` options are a fixed list: an unknown one is an error. `-ffast-math` has no effect.
- `-fno-rtti` has no effect. See [optimization options](command-line.md#speed) for floating-point contraction and exceptions.
- Any `-mavx512*` flag enables AVX-512 F, BW, DQ and VL together.
- Linux executables load at a fixed address unless linked with [`-pie`](command-line.md#linux-shared-libraries).
  Windows uses a fixed address and macOS is always position independent. On Linux the stack and heap are always
  randomized. With `-pie`, use RIP-relative x86-64 assembly (`sym(%rip)`) for global addresses.
  `-D_FORTIFY_SOURCE` and `-D_GLIBCXX_ASSERTIONS` have no effect. `-fhardened` turns on heap checks, bounds checks
  for `[]`, `front` and `back` of `std::vector`, `std::string`, `std::string_view`, `std::array` and `std::span` and
  for `*` and `->` of an empty `std::optional`, and stack canaries on x86-64 (without `-pie`). Other targets warn
  and go without canaries.
- Without `-g` an executable has no symbol table and no unwind tables: `nm` and debuggers see no function names.
- No OpenMP, no `--coverage`, no sanitizers except `-fsanitize=undefined`.

## Language

- C is C23 with GNU extensions (`gnu23`) by default. C++ is C++23 (`__cplusplus` is `202302`); `-std=c++26`
  (`202400`) adds contracts and pack indexing (experimental).
- Every `-std=c++` value below `c++26` compiles C++23: no `std::auto_ptr`, `register` or `throw(...)`.
- C89 forms (implicit `int`, undeclared functions) are errors with every `-std`; GCC 14 accepts them with
  `-std=gnu89`.
- Modules: only `import std;` and `import std.compat;`.
- No Objective-C or Objective-C++ yet, and no `-framework`.
- No decimal floats, nested functions, `.intel_syntax` or `ms_abi`.
- No `ifunc`, `target` multiversioning, `weakref` or `#pragma weak`.
- Clang-style `ext_vector_type` is available on [arm64](targets.md#arm-simd).
- `_BitInt` is at most 128 bits.
- No single object of 4 GiB or more (`malloc` has no limit).
- In C++, `offsetof(S, a[n])` needs a constant `n`.
- On Linux and Apple silicon, separate objects and programs linked against shared libraries
  use real function addresses. In the closed whole-program mode, function pointers can hold small
  numeric identifiers. Assembly that calls through one of these identifiers, or puts one on a
  new stack as a return address (hand-written fiber switches), crashes. Call the function by name from a
  file-scope `asm` block (`call f`, `jmp f`); an `asm` statement inside a function cannot name it yet.
- Machine code made at run time (a JIT) is callable through a cast pointer with up to 5 integer and 8
  floating-point arguments and a word-sized or `void` result, not variadic.
- `musttail`: the call is a jump when all its arguments are passed in registers and nothing in the caller's frame can
  reach the callee (at `-O0` too on x86-64 and WebAssembly). Any other `musttail` call stays an ordinary call, with
  a `-Wmusttail` warning that says why; GCC and Clang reject such a call.

## Numbers

- Math results can differ from glibc's in the last digit; Triac's are usually the correctly rounded ones.
- Math functions report errors through the floating-point flags. A few also set `errno`: sin, cos, tan, sincos,
  sinh, cosh, acosh, atanh, log10, erfc, tgamma, lgamma, and their `float` forms but sinf, cosf and sincosf; the
  `long double` forms do not.
- At `-O1` and above the default rounding mode is assumed, and constant operations are folded without raising
  their floating-point flags (`#pragma STDC FENV_ACCESS ON` is ignored).
- `_Float16` and `__bf16` are experimental: computed in `float`, rounded when stored.
- On arm64, macOS and WebAssembly `long double` has `double`'s precision. On Windows it is the 80-bit type of
  x86-64 Linux, in 16 bytes.
- `long double _Complex` is `double _Complex`.
- A bit-field wider than `int` keeps its declared type in arithmetic, as in Clang.

## Libraries

- `rand()` is a PCG generator: seeded sequences differ from GCC's. Fast engines: `ftl::pcg32`, `ftl::pcg64`.
- See [library additions](library.md) for `<ftl/debug.h>`, the PCG engines and the [FTL libraries](ftl-libraries.md).
- A core of the library needs no `#include`: `std::string`, `std::vector`, `std::function`, `uint32_t`, `size_t` (in C too) compile without their headers, which GCC and Clang reject. The rest (`std::map`, `std::optional` ...) needs its header.
- Seeded `<random>` distributions, `std::shuffle` and `std::sample` print other values than GCC's, also under `-fstrict-std`; the engines (`std::mt19937` ...), `std::seed_seq` and `std::generate_canonical` match.
- `std::sort`, `std::partial_sort`, `std::nth_element` and the heap functions may leave equal elements (`-0.0` and `0.0`, records with equal keys) in another order than GCC, and make a different number of copies and moves.
- The C Bessel functions (`j0`, `y0`, `jn` ...) are not provided, and `__cpp_lib_math_special_functions` is not defined; the C++17 ones (`std::cyl_bessel_j`, `std::cyl_neumann`, `std::sph_bessel` ...) are.
- `-fstrict-std` gives libstdc++'s `std::hash` values and glibc's `rand()` sequence.
- Unordered containers iterate in another order than GCC's, also under `-fstrict-std`.
- With an integer, enum or pointer key, `merge` between an unordered container that uses `std::hash` (one that cannot
  throw) and one that uses another hash function moves the elements to new nodes: references to them end, and they
  must be movable. Their node handle types differ, too. GCC rejects most such calls.
- Out of memory, `new` throws `std::bad_alloc` only inside a `try` block of the same function; elsewhere, and in
  containers and strings, the program stops.
- Project definitions of C functions such as `getopt_long` and `strnlen` take precedence over the runtime.
  Literal `printf` and `scanf` formats can expand directly, bypassing a replacement function.
- Global C++ allocation and deallocation replacements can come from another source or Triac archive.
- Containers, strings, `std::make_shared` and `std::function` do not call a replaced `operator new`.
- A program that defines its own `malloc` and `free` gets the library's allocations through them too.
  If the replacement heap cannot satisfy an `aligned_alloc` request, Triac releases that block and
  reports `ENOMEM`. Supply a matching `aligned_alloc` for stronger alignment guarantees.
- `std::vector<bool>` stores one byte per element.
- `sizeof` of library types differs (`std::string` is 24 bytes).
- `std::string::iterator` and `std::vector<char>::iterator` are one type (as in libc++); `std::reverse_iterator` of
  a trivially copyable iterator is trivially copyable.
- `std::formatter` for `std::vector<bool>::reference` needs `<format>`.
- `std::streampos` is a `long`.
- No C++98 binders (`bind1st`, `mem_fun` ...) or `<strstream>`.
- `std::regex` is ECMAScript only: a POSIX grammar compiles and throws `std::regex_error` at run time.
  `std::wregex` is an error.
- Locales: only `"C"`, `"POSIX"`, `"C.UTF-8"` and `""`. `std::locale` with another name throws `std::runtime_error`
  at run time; `setlocale` returns null.
- Wide-character functions (`iswalpha`, `towupper` ...) know only ASCII.
- `scanf` follows the C standard where glibc does not: a field that only begins a number (`"12e+3"` read with `%4lf`, `"0xZ"` with `%x`, `"0b2"` with `%b`) is a matching failure, not 12 or 0.
- On Apple silicon, use `-liconv` for the SDK's `iconv`. The built-in library supports UTF-8 only.
- Time zones: `std::chrono` knows only UTC; on Linux `localtime` and `TZ` use the system's zone files.
- No DNS on Linux: `getaddrinfo` takes numeric addresses, `localhost` and `/etc/hosts` names.
  On macOS and Windows it uses the system's resolver.
- Linux supports deferred thread cancellation at `pthread_testcancel` and condition variable waits.
  Other targets return `ENOSYS` from `pthread_cancel`. Robust mutexes behave as normal ones.
  `mq_notify` with `SIGEV_THREAD` is unsupported.
