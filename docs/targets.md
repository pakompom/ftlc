# Targets

Each compiler binary targets one platform. See [building for other targets](build.md#other-targets)
to build a cross compiler. All targets support C and C++.

| Target | Output | Build modes |
|---|---|---|
| [x86-64 Linux](targets/x64-linux.md) | Static or dynamic ELF executable | Whole program, incremental |
| [arm64 Linux](targets/a64-linux.md) | Static or dynamic ELF executable | Whole program, incremental |
| [macOS on Apple silicon](targets/a64-macos.md) | Mach-O executable or dylib | Whole program, incremental |
| [Windows x64](targets/x64-windows.md) | PE executable | Whole program |
| [WebAssembly](targets/wasm.md) | WASI module (32 or 64 bit) | Whole program |

[Pascal](pascal.md) runs on both Linux targets and Apple silicon.
Upstream considers x86-64 Linux stable and the other targets experimental.

## Arm SIMD

Both arm64 targets support automatic NEON vectorization, GNU `vector_size`
and Clang-style `ext_vector_type` swizzles. For example, `v.xy = v.yx`
reads both lanes before writing either one. A three-float vector occupies
16 bytes. Packed boolean vectors are unsupported.

Include `<arm_neon.h>` explicitly. Triac leaves `__ARM_NEON` undefined so
libraries requiring the full intrinsic set keep their portable path.
The [implemented subset](../src/rt/prelude/arm_neon.hpp) includes fused
arithmetic, comparisons, reductions, conversions, shuffles, saturating
operations and interleaved loads and stores.

The C calling convention passes 64-bit and 128-bit vectors by value.
Homogeneous aggregates of up to four same-width vectors, including NEON
tuples, use one SIMD register per vector. If the remaining registers
cannot hold the group, the entire argument goes on the stack.
