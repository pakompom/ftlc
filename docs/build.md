# Build from source

Run this from the checkout in Bash or zsh. On Linux use Clang 20 or newer
with a C++23 standard library, or set `CXX=triac` to reuse an installed compiler.
On Apple silicon use an installed arm64 compiler (`triac`) or the [Clang build](#apple-silicon)
below. See [installation](install.md) to use the result outside the checkout.

```sh
(
  set -e
  cxx=${CXX:-clang++}
  case "$(uname -s)-$(uname -m)" in
    Linux-x86_64)  target=x64-linux; defs=(-DFTL_ARCH_X64 -DFTL_OS_LINUX) ;;
    Linux-aarch64) target=a64-linux; defs=(-DFTL_ARCH_A64 -DFTL_OS_LINUX -fsigned-char) ;;
    Darwin-arm64)  target=a64-macos; defs=(-DFTL_ARCH_A64 -DFTL_OS_MACOS); cxx=triac ;;
    *) exit 1 ;;
  esac
  mkdir -p build/gen
  flags=(-std=c++23 "${defs[@]}" -Isrc -Ibuild/gen)
  "$cxx" "${flags[@]}" -O0 src/tools/mkembed.cpp -o build/mkembed
  build/mkembed src build/gen "$target"
  "$cxx" "${flags[@]}" -O0 src/tools/mkimage.cpp -o build/mkimage
  build/mkimage build/gen/libimage.bin build/gen/libimage_embed.cpp
  if [[ ${cxx##*/} != triac ]]; then
    "$cxx" "${flags[@]}" -O0 src/unity.cpp -o build/stage0
    cxx=build/stage0
  fi
  "$cxx" "${flags[@]}" -O3 src/unity.cpp -o build/triac
  build/triac --version
)
```

For backend edits, rebuild `src/unity.cpp` alone. After changing Pascal
library sources, rerun `mkembed` for the target first. It picks up lowercase
`.pas` files in `src/pascal/rtl/units` and assembles the runtime according to
`src/pascal/rtl/runtime/order.txt`. C/C++ frontend, header or runtime edits
also require regenerating the image with `mkimage`.

## Apple silicon

With Homebrew LLVM, the following builds the compiler directly with Clang
and embeds precompiled runtime functions. Set `LLVM` to use another LLVM prefix
with static libc++ and libc++abi. Add `--pgo` before the output directory to
train the compiler on the bundled examples and a self-build.

```sh
src/tools/macos_clang.sh build/clang
build/clang/triac --version
```

## Regression tests

Use Python 3.8 or later. The tests build independent libraries with the system
C compiler. On Linux install `cc`, GNU binutils and libc development headers.
On macOS install the Xcode command line tools.

```sh
python3 -B tests/separate.py build/triac
python3 -B tests/separate.py build/triac -j8 driver templates
python3 -B tests/separate.py build/triac driver.header_search
python3 -B tests/separate.py build/triac pascal
```

Use `-j` to limit parallel cases, or pass a group or `group.case` name.
`--reuse DIR` skips running previously passing binaries with unchanged
contents and inputs. Omit it before a release.

Each case has its own directory and cache. See the [C++](../tests/cpp/cases.py)
and [Pascal](../tests/pascal/driver.py) examples. For edits, check both
program output and the number of files recompiled.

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
build/triac "${flags[@]}" src/tools/mkimage.cpp -o build/mkimage-$target
build/mkimage-$target "$gen/libimage.bin" "$gen/libimage_embed.cpp"
build/triac "${flags[@]}" src/unity.cpp -o build/cross-$target
build/cross-$target "${flags[@]}" -fsigned-char src/unity.cpp -o build/$target/triac
```

See the [upstream build notes](https://github.com/rysana-os/ftlc/blob/0.5.10/docs/build.md)
for other target defines and the optional release runtime cache.
