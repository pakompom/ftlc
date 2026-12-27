# Incremental C and C++ on Apple silicon

This is **pakompom/ftlc**, an experimental fork of [FTLC](https://github.com/rysana-os/ftlc).
It adds incremental builds and native library support on arm64 macOS. The default
command still optimizes the program as a whole.

## Try it

[Build the fork from source](docs/build.md#apple-silicon) with an existing FTLC compiler.
The upstream installer and `ftlc upgrade` install upstream releases.
Run this example from the checkout after building.

```sh
mkdir -p build/example
cd build/example
printf '%s\n' '#include <stdio.h>' 'int value(void);' 'int main(void) { printf("%d\n", value()); }' > main.c
echo 'int value(void) { return 1; }' > value.c
../ftlc --separate --time main.c value.c -o app && ./app
echo 'int value(void) { return 2; }' > value.c
../ftlc --separate --time main.c value.c -o app && ./app
```

The first build compiles both files and prints `1`. The second compiles only
`value.c`, relinks, and prints `2`. A third unchanged build can skip the link.
The cache lives beside the executable in `app.ftlc/`. No daemon is needed.

## Choosing a build mode

- **Default** keeps cross-file inlining. Try it for release builds or after changing a widely used header.
- **[`--separate`](docs/command-line.md#iterating-on-apple-silicon)** caches machine code per source.
  Use the flag at both compile and link time with an existing build system.
- **`--live=<file>`** keeps a parsed unity build in memory for repeated function edits.
  It cannot link dynamic libraries.

The default and separate modes can [call dylibs and frameworks through C interfaces](docs/targets/a64-macos.md).
The compiler still supplies its own runtime and C++ library. It cannot consume
Clang objects or static archives, or produce dylibs.

See the [regression tests](docs/build.md#regression-tests), [command line](docs/command-line.md),
[language differences](docs/differences.md) and [upstream target list](docs/targets.md).

## License and attribution

MIT, with a runtime exception: programs you compile with FTLC are yours. A few math routines are from LLVM and
Arm, under Apache 2.0 with LLVM exceptions ([LICENSE](LICENSE)).

FTLC and its logo are trademarks of Rysana, Inc.; please give a modified version a different name.
