# pakompom/ftlc

An experimental fork of [FTLC 0.5.5](https://github.com/rysana-os/ftlc/tree/0.5.5).
One compiler builds native programs from C23, C++23 and a subset of Delphi
and Free Pascal. By default it optimizes the whole program at `-O3`.

## What this fork adds

- [FTLPas](docs/pascal.md), an experimental Pascal frontend for Linux
  and Apple silicon. It supports units, classes, generics, exceptions and
  managed values. The runtime and library units are embedded in `ftlc`.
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

[Build from source](docs/build.md). Edit one source and repeat the build
to see which files recompile.

```sh
build/ftlc --separate --time main.cpp util.cpp -o app
```

For Pascal, save this as `hello.pas`. No Free Pascal installation is needed.

```pascal
program Hello;
uses SysUtils;
begin
  WriteLn(UpperCase('Hello, Pascal!'))
end.
```

```sh
build/ftlc run hello.pas
build/ftlc --separate --time hello.pas -o hello
```

[Start here](docs/start-here.md) · [Pascal options](docs/command-line.md#pascal) ·
[Differences from GCC and Clang](docs/differences.md) ·
[Regression tests](docs/build.md#regression-tests) · [Targets](docs/targets.md)

## License and attribution

The [MIT license](LICENSE) includes a runtime exception for compiled programs.
Some math routines come from LLVM and Arm under Apache 2.0 with LLVM exceptions.

FTLC and its logo are trademarks of Rysana, Inc. Please give a modified version a different name.
