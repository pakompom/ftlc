# Targets

| Target | Upstream status | Page |
|---|---|---|
| x86-64 Linux | stable; the released binary | [x64-linux](targets/x64-linux.md) |
| arm64 Linux | experimental; a released binary | [a64-linux](targets/a64-linux.md) |
| macOS (Apple silicon) | experimental; a released binary | [a64-macos](targets/a64-macos.md) |
| Windows (x64) | experimental; a released binary | [x64-windows](targets/x64-windows.md) |
| WebAssembly (WASI) | experimental; released as modules | [wasm](targets/wasm.md) |

Each target has its own compiler binary. See [building from source](build.md)
for this fork. Experimental targets have had less real-world use.

## Arm SIMD

Both arm64 targets support automatic NEON vectorization, GNU `vector_size`
and Clang-style `ext_vector_type` swizzles. For example, `v.xy = v.yx`
reads both lanes before writing either one. A three-float vector occupies
16 bytes. Packed boolean vectors are unsupported.

Include `<arm_neon.h>` explicitly. FTLC leaves `__ARM_NEON` undefined so
libraries requiring the full intrinsic set keep their portable path.
The [implemented subset](../src/rt/prelude/arm_neon.hpp) includes fused
arithmetic, comparisons, reductions, conversions, shuffles, saturating
operations and interleaved loads and stores.

The C calling convention passes 64-bit and 128-bit vectors by value.
Homogeneous aggregates of up to four same-width vectors, including NEON
tuples, use one SIMD register per vector. If the remaining registers
cannot hold the group, the entire argument goes on the stack.
