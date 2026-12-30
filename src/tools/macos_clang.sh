#!/bin/bash
# Native Apple silicon build. Run from the checkout root with Homebrew LLVM
# or set LLVM to a prefix containing clang++, llvm-profdata and static libc++.
set -euo pipefail
pgo=0
if [[ ${1:-} == --pgo ]]; then pgo=1; shift; fi
out=${1:-build/clang}
compiler=$out/triac
llvm=${LLVM:-$(brew --prefix llvm)}
cxx=$llvm/bin/clang++
prof=$llvm/bin/llvm-profdata
mkdir -p "$out/gen"
tmp=$(mktemp -d "$out/training.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/records"
export FTLC_NOCACHE=1
flags=(-std=c++23 -DFTL_ARCH_A64 -DFTL_OS_MACOS -Isrc "-I$out/gen")
# The allocator reads a size class immediately before the returned pointer.
# Keep that allocation visible to Clang and its operators private to FTLC.
host=("$cxx" "${flags[@]}" -mcpu=native -ffp-contract=off -fno-assume-sane-operator-new)
libs=(-nostdlib++ "$llvm/lib/c++/libc++.a" "$llvm/lib/c++/libc++abi.a" -Wl,-dead_strip,-no_exported_symbols)
samples=(src/tools/train/{hello.c,printf.c,files.c,math.c,threads.c,hello.cpp,app.cpp,containers.cpp,strings.cpp,regex_exc.cpp})

echo "Building the runtime image and bootstrap compiler"
"$cxx" -std=c++23 -O1 src/tools/mkembed.cpp -o "$tmp/mkembed"
"$tmp/mkembed" src "$out/gen" a64-macos
"${host[@]}" -O1 src/tools/mkimage.cpp "${libs[@]}" -o "$tmp/mkimage"
"$tmp/mkimage" "$out/gen/libimage.bin" "$out/gen/libimage_embed.cpp"
"${host[@]}" -O0 src/unity.cpp "${libs[@]}" -o "$tmp/bootstrap"

# Native objects use a different ABI and optimization context. Record both.
echo "Recording precompiled runtime functions"
for opt in -O0 -Odev -O3; do
    for f in "${samples[@]}"; do
        FTLC_RTMEMO_RECORD=$tmp/records "$tmp/bootstrap" -w "$opt" "$f" -o /dev/null
        FTLC_RTMEMO_RECORD=$tmp/records "$tmp/bootstrap" -w "$opt" --separate -c "$f" -o "$tmp/unit.o"
    done
done
"$tmp/mkembed" --rtmemo "$tmp/records" "$out/gen"
host+=(-O2 -DFTLC_RTMEMO_IMAGE)

if (( ! pgo )); then
    "${host[@]}" src/unity.cpp "${libs[@]}" -o "$compiler"
    "$compiler" --version
    exit 0
fi

echo "Building the instrumented compiler"
"${host[@]}" -fprofile-generate -mllvm -pgo-temporal-instrumentation src/unity.cpp "${libs[@]}" -o "$tmp/train"

# Return through exit so LLVM writes its counters. Keep the large self-build
# from drowning out the common short compilations in the profile.
echo "Training on C, C++, native objects and the compiler"
train() { FTLC_PROFILE=/dev/null LLVM_PROFILE_FILE="$tmp/$1.profraw" "$tmp/train" -w "${@:2}"; }
for f in "${samples[@]}"; do
    train "${f##*/}-whole" -O3 "$f" -o /dev/null
    train "${f##*/}-unit" -Odev --separate -c "$f" -o "$tmp/unit.o"
done
train self -O3 "${flags[@]}" -DFTLC_RTMEMO_IMAGE src/unity.cpp -o /dev/null
"$prof" merge "$tmp"/*-*.profraw -o "$tmp/short.profdata"
"$prof" merge -weighted-input=12,"$tmp/short.profdata" "$tmp/self.profraw" -o "$tmp/all.profdata"
"$prof" order "$tmp/short.profdata" -o "$tmp/names"
sed -e '/^#/d' -e 's/^/_/' "$tmp/names" > "$tmp/order"

echo "Building the optimized compiler"
"${host[@]}" -fprofile-use="$tmp/all.profdata" src/unity.cpp "${libs[@]}" -Wl,-order_file,"$tmp/order" -o "$compiler"
"$compiler" --version
