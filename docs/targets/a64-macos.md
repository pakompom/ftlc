# macOS (Apple silicon)

Experimental: macOS 11 or later on Apple silicon (no Intel Macs, no iOS).

- Output is a signed Mach-O executable or dylib. See [linking on Apple silicon](../command-line.md#apple-silicon).
- `int64_t` is `long` (Apple uses `long long`). `long double` is 8 bytes.
- `-S` uses Xcode's `objdump`. Use `-o -` to print the listing.
- `-g` supports LLDB function and source breakpoints. Local variable locations are unavailable.
- The linker uses shared jumps for calls beyond the 128 MiB branch range.
  Each group of roughly 120 MiB reserves up to 65,536 jumps. A single oversized
  function or a full jump area can still exceed the limit.

## Darwin ABI

C callbacks on library-created threads acquire Triac thread state on first
entry unless the compiler proves the callback is a leaf that needs no thread
state. `<dlfcn.h>` uses dyld. Normal exit runs Triac cleanup before libSystem
finalizers. Triac's default allocator can free and resize Darwin malloc-zone
allocations. Native libraries that take ownership need a compatible allocator.

Some flags and error numbers differ from Darwin. Apple Blocks use the native
copy and dispose ABI without Objective-C signature metadata. Objective-C, ARC
and Linux-only calls are unsupported. Inline assembly supports selected hints,
barriers and system registers.

See [Arm SIMD](../targets.md#arm-simd) for ordinary vectors and NEON tuples.
Wider vectors travel by address and have 16-byte alignment.

Standalone vectors smaller than eight bytes use one 32-bit integer register
or stack slot per argument. A single element returns in `s0`. Two or four
elements return in widened lanes of `d0`, while a three-byte vector returns
in `w0` through `w2`. These rules apply to GNU and Clang vector declarations.
