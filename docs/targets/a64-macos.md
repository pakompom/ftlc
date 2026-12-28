# macOS (Apple silicon)

Experimental: macOS 11 or later on Apple silicon (no Intel Macs, no iOS).

- Output: a signed Mach-O executable.
- Programs see FTLC's own C library; Linux-only calls (`epoll`, `inotify`, ...) are compile errors.
- `int64_t` is `long` (Apple: `long long`); `long double` is 8 bytes.
- `ftlc -O3 -S kernel.c -o -` prints a listing of the generated instructions. It
  uses Apple's `objdump` from the Xcode command line tools. Omit `-o -` to write
  `kernel.s`. The listing is intended for inspection.
- No dylib output or object files and static archives from other compilers.
- Whole-program and `--separate` links can span more than 128 MiB of instructions.
  Calls beyond the arm64 branch range use shared direct jumps between functions.
  The linker reserves 256 KiB for up to 65,536 jumps per roughly 120 MiB of code.
  It cannot split a single oversized function or grow a full island after placement.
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

The optimizer can use NEON for integer and floating-point loops and for
independent operations on four 32-bit values or two doubles. GNU vectors
of 32 and 64 bytes use multiple 128-bit registers when supported.
Inline assembly is limited to selected hints, barriers and system registers.

Both arm64 targets include a [subset of `<arm_neon.h>`](../../src/rt/prelude/arm_neon.hpp).
The 128-bit operations include floating-point comparisons, masks and selection,
fused multiply-add and subtract, min/max, square root, rounding, conversions,
reductions, lane shuffles, integer shifts and saturating arithmetic. Use
`vld2q` through `vld4q` and the matching stores for interleaved data.
The header also supplies 64-bit halves, widening and narrowing operations.

GNU `vector_size(16)` and Clang `ext_vector_type` expressions share the
same AArch64 SIMD lowering. For example, `typedef float float3
__attribute__((ext_vector_type(3)));` declares a 16-byte vector with three
accessible lanes. A swizzle such as `v.xy = v.yx` reads both lanes before
writing either one. Packed boolean vectors are unsupported.

Include the header explicitly. FTLC leaves `__ARM_NEON` undefined so libraries
that need the full intrinsic set keep their portable path. Plain 64-bit and
128-bit vectors can be passed by value through the Darwin C ABI, including
callbacks. Homogeneous aggregates of up to four same-width vectors, including
NEON tuples, use one SIMD register per vector. If the argument does not fit
in the remaining registers, the whole group goes on the stack.
Wider vectors travel by address and have 16-byte alignment.

Standalone vectors smaller than eight bytes use one 32-bit integer register
or stack slot per argument. A single element returns in `s0`. Two or four
elements return in widened lanes of `d0`, while a three-byte vector returns
in `w0` through `w2`. These rules apply to GNU and Clang vector declarations.
