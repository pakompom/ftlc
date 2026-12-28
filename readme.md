# pakompom/ftlc

An experimental fork of [FTLC 0.5.1](https://github.com/rysana-os/ftlc/tree/0.5.1),
a C23 and C++23 compiler with its own runtime and standard libraries. This fork
focuses on multi-file programs on Apple silicon and x86-64 and arm64 Linux.
The default build still optimizes all sources together at `-O3`.

## What this fork adds

- **[Incremental builds](docs/command-line.md#incremental-builds).**
  On Linux and arm64 macOS, `--separate` compiles each translation unit to machine code
  and reuses unchanged objects across runs. No daemon is needed. For large
  source files it can also reuse individual functions after inlining.
- **[Linux shared libraries](docs/command-line.md#linux-shared-libraries).**
  Both modes can link ELF shared libraries such as SDL and OpenGL and call
  into them through C interfaces. The linker handles startup, callbacks,
  thread-local storage and PIE. Programs with no external library remain static.
- **[Native macOS libraries](docs/targets/a64-macos.md#calling-native-libraries-in-this-fork).**
  Both whole-program and separate builds can call dylibs and frameworks through
  C interfaces. Use `-L`, `-l` and `-framework` at link time or `dlopen` and
  `dlsym` at run time. Callbacks can enter FTLC code from library-created threads.
- **[Arm SIMD](docs/targets/a64-macos.md#neon-intrinsics).** On macOS and arm64
  Linux, a subset of `<arm_neon.h>` and Clang-style `ext_vector_type` swizzles
  complement upstream's automatic vectorization. The Darwin calling convention
  supports passing vectors and NEON tuples by value.
- **Code generation.** AArch64 improvements include paired vector loads and
  stores, multiplies that read a single vector lane, and inline expansion of
  explicit builtins such as `__builtin_sqrtf` in native objects. `-fbuiltin`
  lets the compiler assume standard behavior for selected math, memory and
  string functions. Leave it off if you provide replacements.
  `-ffp-contract=fast` allows fused scalar multiply-adds, which can change rounding.
- **C++ and runtime fixes.** These cover name lookup and overload resolution,
  templates involving file-local types, static initialization order,
  `thread_local` destruction and replacement allocators. `-fno-exceptions`
  disables C++ exception handling.
- **[Mach-O and debugging](docs/targets/a64-macos.md).** The linker handles
  calls beyond arm64's 128 MiB branch range. `-g` gives LLDB function names and
  source lines in both modes. Local variable locations are unavailable.
  Use `-S` on a whole-program build to inspect the generated instructions
  with Apple's command line tools.

## Try it

Follow the [Linux bootstrap](docs/build.md#linux) or build on Apple silicon
with [an existing FTLC](docs/build.md#apple-silicon) or
[Homebrew LLVM](docs/build.md#optional-native-clang-build).
Check for `pakompom fork` in the output of `--version`. The upstream installer
and `ftlc upgrade` install upstream releases.

Run this example from the checkout with the self-hosted compiler. For the
Clang build, use `../clang/ftlc` in place of `../ftlc`.

```sh
mkdir -p build/example
cd build/example
printf '%s\n' '#include <stdio.h>' 'int value(void);' 'int main(void) { printf("%d\n", value()); }' > main.c
echo 'int value(void) { return 1; }' > value.c
../ftlc --separate --time main.c value.c -o app && ./app
echo 'int value(void) { return 2; }' > value.c
../ftlc --separate --time main.c value.c -o app && ./app
../ftlc --separate --time main.c value.c -o app && ./app
```

Watch the compiled count drop from `2/2` to `1/2` to `0/2`. The first run
prints `1`. The second rebuilds only `value.c`, relinks and prints `2`. The
third skips the link and prints `2` again. The cache is in `app.ftlc/`.

## Choosing a build mode

- **Default** keeps cross-file inlining. Try it for release builds, clean
  builds or after changing a widely used header.
- **`--separate`** trades cross-file inlining for faster local edits. Pass it
  at both compile and link time. You can use `ar` to package these objects.
  Rebuild your own objects and archives when switching compiler versions.
- **`--live=<file>`** on arm64 macOS keeps a parsed unity build in memory for repeated
  function edits. This experimental mode cannot link dynamic libraries.

FTLC produces executables. It cannot produce shared libraries or link objects and
static archives from other compilers. Keep C++ containers, exceptions and
`FILE *` on their own side of a native library boundary.

See the [command line](docs/command-line.md), [differences from GCC and Clang](docs/differences.md),
[regression tests](docs/build.md#regression-tests) and [upstream target list](docs/targets.md).

## License and attribution

The [MIT license](LICENSE) includes a runtime exception for compiled programs.
Some math routines come from LLVM and Arm under Apache 2.0 with LLVM exceptions.

FTLC and its logo are trademarks of Rysana, Inc. Please give a modified version a different name.
