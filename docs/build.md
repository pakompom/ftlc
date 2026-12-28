# Build from source

## Apple silicon

Use an existing arm64 macOS `ftlc` as the bootstrap compiler. These commands
work with [upstream 0.5.1](https://github.com/rysana-os/ftlc/releases/tag/0.5.1).
Run them from the checkout in zsh or Bash. The result is `build/ftlc`, which
leaves the bootstrap compiler in place.

```sh
(
  set -e
  mkdir -p build/gen
  flags=(-std=c++23 -O3 -DFTL_ARCH_A64 -DFTL_OS_MACOS -Isrc -Ibuild/gen)
  ftlc -std=c++23 -O3 src/tools/mkembed.cpp -o build/mkembed
  build/mkembed src build/gen a64-macos
  ftlc "${flags[@]}" src/tools/mkimage.cpp -o build/mkimage
  build/mkimage build/gen/libimage.bin build/gen/libimage_embed.cpp
  ftlc "${flags[@]}" src/unity.cpp -o build/ftlc
  build/ftlc --version
)
```

The version line should include `pakompom fork`. Rerun the whole block after
changing the runtime or embedded headers. For a compiler-only edit, the
existing image can be reused.

```sh
ftlc -std=c++23 -O3 -DFTL_ARCH_A64 -DFTL_OS_MACOS -Isrc -Ibuild/gen src/unity.cpp -o build/ftlc
```

### Optional native Clang build

On Apple silicon, build from source without an existing FTLC binary using
Homebrew LLVM (`brew install llvm`). Set `LLVM` to a different LLVM prefix
if it contains Clang, llvm-profdata and the static libc++ and libc++abi
libraries. The script tunes the compiler for the current CPU. It writes
`ftlc` in the directory you specify and leaves the self-hosted build alone.

```sh
src/tools/macos_clang.sh build/clang
```

The native build embeds precompiled C runtime functions for `-O0`, `-Odev`
and `-O3` in both whole-program and native object mode. A hit skips the
function's local optimization and code generation. Its calls and data
references still bind to the current program. Debug builds skip this table.
It is independent of the edit cache and needs no running process.

To also profile the compiler and order its functions by first use, run

```sh
src/tools/macos_clang.sh --pgo build/native
```

The training set consists of ten C and C++ examples from `src/tools/train`
as whole programs at `-O3` and individual objects at `-Odev`, plus one
`-O3` self-build. The small builds have weight 12 and the self-build has
weight 1. This profile optimizes FTLC itself. It has no effect on the
default optimization flags of programs compiled with it.

## Linux

On x86-64 or arm64, use Bash and a C++23 toolchain. This bootstrap uses
Clang to build the tools and a first compiler. FTLC then builds
the optimized compiler. Clang 20 or newer is recommended. Clang 18 can
crash generating code for recursive lambdas on arm64.

```sh
(
  set -e
  case $(uname -m) in
    x86_64) target=x64-linux; arch=(-DFTL_ARCH_X64) ;;
    aarch64) target=a64-linux; arch=(-DFTL_ARCH_A64 -fsigned-char) ;;
    *) exit 1 ;;
  esac
  mkdir -p build/gen
  flags=(-std=c++23 -DFTL_OS_LINUX "${arch[@]}" -Isrc -Ibuild/gen)
  "${CXX:-clang++}" "${flags[@]}" -O0 src/tools/mkembed.cpp -o build/mkembed
  build/mkembed src build/gen "$target"
  "${CXX:-clang++}" "${flags[@]}" -O0 src/tools/mkimage.cpp -o build/mkimage
  build/mkimage build/gen/libimage.bin build/gen/libimage_embed.cpp
  "${CXX:-clang++}" "${flags[@]}" -O0 src/unity.cpp -o build/stage0
  build/stage0 "${flags[@]}" -O3 src/unity.cpp -o build/ftlc
  build/ftlc --version
)
```

With an existing native FTLC, set `CXX=ftlc` before running the block.
For linking system libraries, see [Linux shared libraries](command-line.md#linux-shared-libraries).

## Regression tests

Use Python 3.8 or later. On Linux, install `cc`, GNU binutils and the libc
development headers. On Apple silicon, use the Xcode command line tools.
The host C compiler builds independent libraries to exercise the system
calling convention. The tests
compile and run small programs and check their output across edits. Cases
run in parallel, each with a fresh working directory and cache. Edits within
one case always run in order.

```sh
python3 -B tests/separate.py build/ftlc
python3 -B tests/separate.py build/ftlc -j8 driver templates
python3 -B tests/separate.py build/ftlc driver.header_search
```

The shared groups are `driver`, `memory`, `runtime`, `templates`, `cpp` and `native`.
The runner also selects the matching `linux` or `macos` cases.
Use the `group.case` name printed on failure to rerun a single case.
The runner overlaps the macOS launch checks on newly linked executables.
It defaults to two workers per logical CPU, capped at 18. Use `-j1` for
serial execution. This setting controls cases, independently of FTLC's `-j`.
Use `@long_case` for a long sequence of builds or debugger launches so it
starts early in a parallel run.

To add a regression, put the input files in `tests/<group>/<case>/`. The
runner copies them into the case's working directory. In a Python module
directly under `tests/<group>/`, declare `test_<case> = Program("main.cpp")`
for a program that exits successfully without output. List additional inputs
in link order and use `expected=` for stdout. For edits, define
`test_<case>(compiler, work)` and call `check` after each change with the
expected rebuild count and output. See [the C++ cases](../tests/cpp/cases.py)
for both patterns.

For a standalone source, `--separate` already runs whole-program optimization.
The runner also compiles and links an explicit object to exercise the native
ABI. Multi-source and `-l` cases retain an independent whole-program build.

## Upstream release build

The instructions below describe the upstream Linux bootstrap and cross builds.
The release checksums refer to unmodified upstream sources.

With an installed `ftlc`, from the release's top directory:

```sh
flags="-std=c++23 -O3 -Wall -Wextra -Wno-unused-parameter"
mkdir -p build/gen
ftlc -std=c++23 -O3 src/tools/mkembed.cpp -o build/mkembed && build/mkembed src build/gen
ftlc -std=c++23 -O3 -Isrc -Ibuild/gen src/tools/mkimage.cpp -o build/mkimage
build/mkimage build/gen/libimage.bin build/gen/libimage_embed.cpp
ftlc $flags -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage1
```

`build/stage1` is a working compiler. The published binary also carries a cache of precompiled runtime code,
recorded by compiling the programs in `src/tools/train`, and is built twice:

```sh
top=$PWD; mkdir -p build/rtmemo && n=0
for f in src/tools/train/*.c src/tools/train/*.cpp; do for o in -O0 -O3; do n=$((n+1)); mkdir -p build/rtmemo/$n
  (cd build/rtmemo && FTLC_RTMEMO_RECORD="$PWD/$n" FTLC_NOCACHE=1 "$top/build/stage1" $o "$top/$f" -o /dev/null); done; done
build/mkembed --rtmemo build/rtmemo build/gen
memo=-DFTLC_RTMEMO_IMAGE=$(sha256sum build/gen/rtmemo.inc | cut -c1-64)
build/stage1 $flags $memo -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage2
build/stage2 $flags $memo -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage3 && cmp build/stage2 build/stage3
```

`build/stage2` is `ftlc-x64-linux`; its SHA-256 matches `checksums.txt`. Without an `ftlc`, build the first
compiler with GCC 14 or later: `g++ -std=c++23 -O0 -w -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage0`
(and `mkembed`, `mkimage` with g++ the same way), then use `build/stage0` for stage 1.

## Other targets

Targets: `x64-linux`, `a64-linux`, `a64-macos`, `x64-windows`, `wasm64-wasi`, `wasm32-wasi`. For example
`a64-linux`:

```sh
defines="-DFTL_ARCH_A64 -DFTL_OS_LINUX"; target=a64-linux; gen=build/gen/$target
build/mkembed src $gen $target
build/stage2 -std=c++23 -O3 $defines -Isrc -I$gen src/tools/mkimage.cpp -o build/mkimage-$target
build/mkimage-$target $gen/libimage.bin $gen/libimage_embed.cpp
build/stage2 $flags $defines -Isrc -I$gen src/unity.cpp -static -o build/cross-$target   # a cross compiler
mkdir -p build/$target
build/cross-$target $flags $defines -fsigned-char -Isrc -I$gen src/unity.cpp -o build/$target/ftlc   # runs there
```

`-fsigned-char` is needed for a compiler that runs on arm64 Linux: `build/a64-linux/ftlc` is `ftlc-a64-linux` of
`checksums.txt`. With `target=a64-macos` (`-DFTL_ARCH_A64 -DFTL_OS_MACOS`, no `-fsigned-char`),
`build/a64-macos/ftlc` is `ftlc-a64-macos` of `checksums.txt`. The other cross compilers take
`-DFTL_ARCH_X64 -DFTL_OS_WINDOWS` (`x64-windows`), `-DFTL_ARCH_WASM64 -DFTL_OS_WASI` (`wasm64-wasi`) and
`-DFTL_ARCH_WASM32 -DFTL_OS_WASI` (`wasm32-wasi`).
