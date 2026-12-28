# arm64 Linux

Experimental: a cross compiler, and a compiler that runs on arm64 Linux itself.

- [Build the fork from source](../build.md#linux). The upstream installer and `ftlc upgrade` install upstream releases.
- Output is a static ELF executable by default. This fork also supports
  [shared libraries](../command-line.md#linux-shared-libraries) and
  [incremental builds](../command-line.md#incremental-builds). `-pie` works with either link mode.
- `ftlc` and the programs it builds run on every ARMv8.0 CPU, Cortex-A53, A57 and A72 (Raspberry Pi 3 and 4)
  included: each atomic operation uses LSE where the CPU has it, else an LL/SC loop. `-march=armv8.1-a` (or newer, or
  `+lse`) leaves out the check and the loop.
- `long double` has `double`'s precision in 16 bytes, not the 128-bit format GCC uses on arm64 Linux.
- Integer and float loops and GNU vector types use NEON, as does straight-line code on 4 x 32 bits or 2 doubles.
  See [NEON intrinsics](a64-macos.md#neon-intrinsics) for both arm64 targets.
- Inline asm is limited to barriers and hints (`dmb`, `dsb`, `isb`, `yield`, `wfe`, `sev`, `nop`, `brk`), reads of the
  timer and identification registers (`mrs %0, cntvct_el0` ...) and `mrs`/`msr` of `fpcr` and `fpsr`; no x86 intrinsics.
- `-g` writes symbols, types, functions and source lines. Local variable locations are unavailable.
- Optimized code keeps no frame-pointer chain, as on x86-64: `-fno-omit-frame-pointer`, `-g` and `-O0` keep one (x29), for
  profilers and debuggers that walk it.
- Plain `char` is unsigned, as with GCC.
