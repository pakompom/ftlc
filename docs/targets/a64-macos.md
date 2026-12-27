# macOS (Apple silicon)

Experimental: macOS 11 or later on Apple silicon (no Intel Macs, no iOS).

- Output: a signed Mach-O executable.
- Programs see FTLC's own C library; Linux-only calls (`epoll`, `inotify`, ...) are compile errors.
- `int64_t` is `long` (Apple: `long long`); `long double` is 8 bytes.
- `ftlc -O3 -S kernel.c -o -` prints a listing of the generated instructions. It
  uses Apple's `objdump` from the Xcode command line tools. Omit `-o -` to write
  `kernel.s`. The listing is intended for inspection.
- No dylib output or object files and static archives from other compilers.
- `-g` includes function and line information for LLDB in both whole-program and
  `--separate` builds. Compile each object with `-g` to keep its source locations.
  Whole-program builds also include types. Local variable locations are unavailable.

## Calling native libraries in this fork

Use the library's C headers and the usual link flags in a whole-program or `--separate` build.
For example, with Homebrew SDL3 and Apple's OpenGL framework installed, run

```sh
ftlc --separate -O3 main.cpp renderer.cpp -I"$(brew --prefix sdl3)/include" -L"$(brew --prefix sdl3)/lib" -lSDL3 -framework OpenGL -o game
```

FTLC reads arm64 exports from the dylib or the SDK's text stub at link time. It records
the library's install name in the executable. For an install name starting with `@rpath/`,
add a runtime search path such as `-Wl,-rpath,@executable_path/../Frameworks`. A framework
search path (`-F`) or library search path (`-L`) is only used during the build.

- Use `extern "C"` in C++ when the library header does not supply it. The arm64 calling
  convention handles scalar and record arguments, results, variadic calls and callbacks.
  A callback on a library-created pthread acquires FTLC thread state on first entry.
  Direct calls bypass the callback entry check.
- `<dlfcn.h>` uses dyld. Call `dlsym` with the C symbol name and cast the result to the
  exact function pointer type. Keep the handle open while using its addresses. Normal
  exit runs FTLC cleanup before libSystem runs native finalizers and flushes its streams.
- Prefer opaque handles and the library's release functions. FTLC's default allocator can
  free and resize Darwin malloc-zone allocations. If a library takes ownership and calls
  its own `free`, use a compatible library allocator or provide a release callback.
- Keep C++ containers, exceptions, `FILE *` and private runtime structures on their own
  side of the interface. FTLC still supplies its own libc and C++ library. Some flags and
  error numbers differ from Darwin. Imported thread-local variables, Objective-C,
  block literals and calls through blocks are outside this C interface.

These features are local to this fork. The upstream installer and `ftlc upgrade` install
the release compiler. For local checks on Apple silicon, run
`python3 -B tests/separate.py /path/to/ftlc macos` from the checkout. The tests use
Clang to build independent libraries. Omit `macos` to run all groups.

## NEON intrinsics

Both arm64 targets include a [subset of `<arm_neon.h>`](../../src/rt/prelude/arm_neon.hpp).
It covers 128-bit loads, stores, broadcasts, lane reads, integer arithmetic,
comparisons, bitwise operations, sums and basic float and double arithmetic.
For example, `vaddlvq_u8(vld1q_u8(bytes))` sums 16 unsigned bytes into
a 16-bit result. The sum can reach 4080 without wrapping.

Include the header explicitly. FTLC leaves `__ARM_NEON` undefined so libraries
that need the full intrinsic set keep their portable path. Plain 64-bit and
128-bit vectors can be passed by value through the Darwin C ABI, including
callbacks. For records containing vectors, pass a pointer across the library
boundary. FTLC does not classify homogeneous aggregates of vectors yet.
