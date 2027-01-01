# Triac

A compiler for C23, C++23 and a subset of Delphi and Free Pascal. One
executable includes the optimizer, linker, runtime and standard libraries.

[Build from source](docs/build.md) · [First program](docs/start-here.md) ·
[Command line](docs/command-line.md) · [Targets](docs/targets.md) · [Tests](docs/build.md#regression-tests)

## Whole-program and incremental builds

By default, Triac optimizes all inputs together at `-O3`. For frequent edits,
`--separate` caches machine code on disk between builds on Linux and Apple
silicon. No compiler process needs to stay running.

```sh
triac main.cpp render.cpp -o app
triac --separate --time main.cpp render.cpp -o app
```

Edit `render.cpp` and repeat the second command. The
[incremental build](docs/command-line.md#incremental-builds) should report
`1/2 compiled`. Run it again without edits to see `0/2 compiled`.

## Working with existing code

For C and C++ projects, start with the [differences from GCC and Clang](docs/differences.md).
Triac uses its own object format and standard libraries.

- [Link native libraries](docs/command-line.md#libraries) through C interfaces
  on Linux and macOS. On Apple silicon you can also build dylibs, link
  frameworks and use Apple Blocks or metal-cpp.
- Both arm64 targets support [NEON and vector extensions](docs/targets.md#arm-simd).
  Use the [optimizer report](docs/command-line.md#optimizer-report) to see
  which loops were vectorized and which calls were inlined.
- Use `-g` for source breakpoints with GDB on [x86-64 Linux](docs/targets/x64-linux.md)
  or LLDB on [Apple silicon](docs/targets/a64-macos.md).
- [Compile Pascal](docs/pascal.md) together with C and C++ source files.
  The experimental frontend shares the optimizer and linker with both.
- The experimental [FTL libraries](docs/ftl-libraries.md) support JSON,
  compression, cryptography, TLS and HTTP. On Linux they can also compile
  and call C++ functions at run time.

## Origins and license

This project is maintained independently and builds on
[FTLC 0.6.2](https://github.com/rysana-os/ftlc/tree/0.6.2) by Rysana.

The [MIT license](LICENSE) includes a runtime exception for compiled programs.
Some math routines come from LLVM and Arm under Apache 2.0 with LLVM exceptions.
