# Build from source

Run this from the checkout in Bash or zsh. On Linux use Clang 20 or newer
with a C++23 standard library, or set `CXX=ftlc` to reuse an installed compiler.
On Apple silicon use an installed arm64 FTLC or the [Clang build](#apple-silicon)
below. The result should print `pakompom fork`.

```sh
(
  set -e
  cxx=${CXX:-clang++}
  case "$(uname -s)-$(uname -m)" in
    Linux-x86_64)  target=x64-linux; defs=(-DFTL_ARCH_X64 -DFTL_OS_LINUX) ;;
    Linux-aarch64) target=a64-linux; defs=(-DFTL_ARCH_A64 -DFTL_OS_LINUX -fsigned-char) ;;
    Darwin-arm64)  target=a64-macos; defs=(-DFTL_ARCH_A64 -DFTL_OS_MACOS); cxx=ftlc ;;
    *) exit 1 ;;
  esac
  mkdir -p build/gen
  flags=(-std=c++23 "${defs[@]}" -Isrc -Ibuild/gen)
  "$cxx" "${flags[@]}" -O0 src/tools/mkembed.cpp -o build/mkembed
  build/mkembed src build/gen "$target"
  "$cxx" "${flags[@]}" -O0 src/tools/mkimage.cpp -o build/mkimage
  build/mkimage build/gen/libimage.bin build/gen/libimage_embed.cpp
  if [[ ${cxx##*/} != ftlc ]]; then
    "$cxx" "${flags[@]}" -O0 src/unity.cpp -o build/stage0
    cxx=build/stage0
  fi
  "$cxx" "${flags[@]}" -O3 src/unity.cpp -o build/ftlc
  build/ftlc --version
)
```

Regenerate the embedded image after changing the C/C++ runtime, headers or
front end. For Pascal library edits, rerun `build/mkembed src build/gen "$target"`
before rebuilding `src/unity.cpp`. The tool picks up lowercase `.pas` files
in `src/pascal/rtl/units` and joins the shared runtime in `runtime/order.txt`
order. For a backend-only edit, repeating the `src/unity.cpp` build is enough.

## Apple silicon

With Homebrew LLVM, the following builds the compiler directly with Clang
and embeds precompiled runtime functions. Set `LLVM` to use another LLVM prefix
with static libc++ and libc++abi. Add `--pgo` before the output directory to
train the compiler on the bundled examples and a self-build.

```sh
src/tools/macos_clang.sh build/clang
build/clang/ftlc --version
```

## Regression tests

Use Python 3.8 or later. The tests build independent libraries with the system
C compiler. On Linux install `cc`, GNU binutils and libc development headers.
On macOS install the Xcode command line tools.

```sh
python3 -B tests/separate.py build/ftlc
python3 -B tests/separate.py build/ftlc -j8 driver templates
python3 -B tests/separate.py build/ftlc driver.header_search
python3 -B tests/separate.py build/ftlc pascal
```

macOS scans every new program before it starts, which takes most of the time.
With `--reuse DIR` a program that passed before is not started again as long
as its bytes and its inputs are the same. Run without it before a release.

Each case has a fresh directory and cache. Use `-j` to set the number of cases
in parallel or pass the `group.case` name printed on failure to rerun one.
See [the C++ tests](../tests/cpp/cases.py) for examples of `Program` and
`check`. For an edit, check both the output and how many files recompiled.

## Other targets

To build an arm64 Linux compiler on another host, generate its runtime
image and build a cross compiler first. The last command builds the
compiler that runs on the target.

```sh
target=a64-linux
gen=build/gen/$target
flags=(-std=c++23 -O3 -DFTL_ARCH_A64 -DFTL_OS_LINUX -Isrc -I"$gen")
mkdir -p "$gen" "build/$target"
build/mkembed src "$gen" "$target"
build/ftlc "${flags[@]}" src/tools/mkimage.cpp -o build/mkimage-$target
build/mkimage-$target "$gen/libimage.bin" "$gen/libimage_embed.cpp"
build/ftlc "${flags[@]}" src/unity.cpp -o build/cross-$target
build/cross-$target "${flags[@]}" -fsigned-char src/unity.cpp -o build/$target/ftlc
```

See the [upstream build notes](https://github.com/rysana-os/ftlc/blob/0.5.5/docs/build.md)
for other target defines and the optional release runtime cache.
