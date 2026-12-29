# pakompom/ftlc

An experimental fork of [FTLC 0.5.5](https://github.com/rysana-os/ftlc/tree/0.5.5),
a C23 and C++23 compiler with its own runtime and standard libraries. FTLC
optimizes all sources together at `-O3` by default.

## What this fork adds

- [Incremental builds](docs/command-line.md#incremental-builds) on x86-64 Linux,
  arm64 Linux and Apple silicon. `--separate` reuses machine code across edits
  without a running compiler process.
- [Native libraries](docs/command-line.md#libraries) in both build modes. Call
  C interfaces in Linux shared libraries, macOS dylibs and Apple frameworks,
  including callbacks from library threads. On Apple silicon, build dylibs
  and use Apple Blocks with libdispatch and metal-cpp.
- [Arm SIMD](docs/targets.md#arm-simd) with NEON intrinsics,
  Clang-style vector swizzles and improved code generation for vector loads,
  stores and arithmetic.
- [Mach-O and debugging](docs/targets/a64-macos.md) with support for large
  executables and LLDB source breakpoints across separately compiled files.
- C++ fixes for lookup, templates with file-local types, initialization and
  thread-local destruction. See the [compiler options](docs/command-line.md#speed)
  for builtin expansion, floating-point contraction and exception handling.

## Try it

[Build the fork from source](docs/build.md), then run this on a multi-file
project. Edit one source and repeat to see which files recompile.

```sh
build/ftlc --separate --time main.cpp util.cpp -o app
```

[Start here](docs/start-here.md) · [Differences from GCC and Clang](docs/differences.md) ·
[Regression tests](docs/build.md#regression-tests) · [Targets](docs/targets.md)

## License and attribution

The [MIT license](LICENSE) includes a runtime exception for compiled programs.
Some math routines come from LLVM and Arm under Apache 2.0 with LLVM exceptions.

FTLC and its logo are trademarks of Rysana, Inc. Please give a modified version a different name.
