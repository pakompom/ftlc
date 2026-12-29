# FTLPas

FTLPas is an experimental native Pascal compiler based on the pakompom
fork of [FTLC 0.5.5](https://github.com/rysana-os/ftlc/tree/0.5.5).
It also compiles C23 and C++23. It optimizes the whole program at `-O3`
by default.

## What this fork adds

- A [Pascal frontend](docs/pascal.md) for a subset of Delphi and Free
  Pascal, including units, classes, exceptions and managed values. It ships
  its own runtime and compiles without a Free Pascal installation.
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

[Build from source](docs/build.md), then try a small program. The build
commands produce `build/ftlc` for all three languages.

```pascal
program Hello;
uses SysUtils;
begin
  WriteLn(UpperCase('Hello, Pascal!'))
end.
```

Save it as `hello.pas`. [Pascal options](docs/command-line.md#pascal)
cover unit search paths, compiler modes and source export.

```sh
build/ftlc run hello.pas
build/ftlc --separate --time hello.pas -o hello
```

For a multi-file C++ project, edit one source and repeat the build to see
which files recompile.

```sh
build/ftlc --separate --time main.cpp util.cpp -o app
```

[Start here](docs/start-here.md) · [Differences from GCC and Clang](docs/differences.md) ·
[Regression tests](docs/build.md#regression-tests) · [Targets](docs/targets.md)

## License and attribution

The [MIT license](LICENSE) includes a runtime exception for compiled programs.
Some math routines come from LLVM and Arm under Apache 2.0 with LLVM exceptions.

FTLC and its logo are trademarks of Rysana, Inc. Please give a modified version a different name.
