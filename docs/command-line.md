# Command line

```sh
triac [options] <file.c|file.cpp|file.o>...
triac [options] <program.pas|program.dpr>
triac run [options] <file> [args]...      # several files: triac run <files>... -- [args]...
triac help [<topic>]
```

For C and C++ builds, try `CC=triac CXX=triac`. Run `triac help all` for
options or `triac help pascal` for [Pascal](#pascal) flags.

## Output

```sh
triac -o app main.c util.c   # an executable (default name: a.out)
triac -pie -o app main.c     # Linux position-independent executable
triac -c util.c              # an object, for a later triac link only
triac -S main.c              # writes main.s, an assembly listing for reading (needs objdump)
triac -E main.c              # preprocess only
triac -MD -MF dep.d main.c   # make dependencies (also -MMD -MT -MP)
```

For C and C++, `-c` normally stores source text, absolute paths and `-D`
definitions for a whole-program link. Treat these objects and archives as
source. To distribute a program without its sources, ship the executable.

For `#embed` and `__has_embed`, add resource directories with `--embed-directory assets`.
Triac searches these in command-line order after the normal include paths. Each source object
retains its own search order. The compiler cache tracks missing candidates too, so adding a
file in an earlier directory can invalidate a result. A make depfile only lists files found.

## Libraries

`-lm`, `-lpthread` and `-lstdc++` use the bundled runtime. Compile other static
dependencies from source or use Triac objects and archives. Triac cannot link
another compiler's objects or static archives.

On Linux and Apple silicon, both build modes can call C interfaces in shared
libraries. Use `-Ldir -lname` or pass a library path. Add runtime search paths
with `-Wl,-rpath,path` or `-Xlinker -rpath -Xlinker path`.

Use C linkage, plain records and callbacks with matching types. Callbacks can
run on library threads. Keep C++ objects, exceptions, `FILE *`, pthread handles
and `va_list` within their originating runtime. Release memory with the library
that allocated it. Triac cannot import another library's thread-local variables.

### Linux shared libraries

On x86-64 and arm64, dynamic linking requires glibc 2.34 or newer. Install
development packages for headers and unversioned `.so` names.

```sh
triac main.cpp renderer.cpp $(pkg-config --cflags --libs sdl2 gl) -o game
triac --separate main.c -Llib -lengine -Wl,-rpath,'$ORIGIN/lib' -o app
```

- Native builds search the distribution's include directories for headers outside
  Triac's standard library. `-nostdinc` skips this search.
- Use `-fdlopen` or `-ldl` for [runtime loading](shared-libraries.md) if no other
  shared library is linked.
- The loader uses the library's SONAME when present. Override the default
  glibc loader with `-Wl,--dynamic-linker,/path/to/ld-linux.so`.
- Without a shared library the executable is static. Use `-static` to require this.
  Request a position-independent executable with `-pie` or `-static-pie`.
  Compile every separate object for that link with `-fPIE`, `-fPIC` or `-pie`.
- Outgoing variadic calls support promoted scalar arguments up to eight bytes.
  Variadic callbacks, protected data imports and GNU linker scripts are unsupported.

### Apple silicon

```sh
triac main.cpp -I"$(brew --prefix sdl3)/include" -L"$(brew --prefix sdl3)/lib" -lSDL3 -framework OpenGL -o game
triac --separate -dynamiclib api.cpp impl.cpp -install_name @rpath/libexample.dylib -o libexample.dylib
triac -fblocks -std=c++20 -Imetal-cpp compute.cpp -framework Metal -framework Foundation -lobjc -o compute
```

Pass a dylib, framework binary or SDK `.tbd` file directly, or use `-Fdir -framework Name`.
`-iframework dir` adds headers only. `-isysroot dir` overrides `SDKROOT`.
For an install name starting with `@rpath/`, add a search path such as
`-Wl,-rpath,@executable_path/../Frameworks`. See [Darwin ABI details](targets/a64-macos.md).

`-dynamiclib` (also `-shared`) builds a signed dylib in either mode. The install
name defaults to the output path. Use `-current_version` and `-compatibility_version`
for versioned libraries. External C functions and non-TLS data are public by
default. Use `extern "C"` in C++ and `-fvisibility=hidden` with
`__attribute__((visibility("default")))` to export just your API. Finish callbacks
and join threads using the library before `dlclose`.

`-fblocks` enables Apple Blocks in C and C++. Captures are read-only by default.
Use `__block` for shared mutable storage. To keep a capturing Block after its
scope ends, use `Block_copy` and pair it with `Block_release` from `<Block.h>`.
APIs such as `dispatch_async` copy the Block themselves.

For [metal-cpp](https://developer.apple.com/metal/cpp/), put
`NS_PRIVATE_IMPLEMENTATION` and `MTL_PRIVATE_IMPLEMENTATION` before the headers
in one source file. Add `CA_PRIVATE_IMPLEMENTATION` and `-framework QuartzCore`
when using the QuartzCore wrappers.

## Incremental builds

On Linux and Apple silicon, repeat the same command after each edit.
C and C++ cache individual files. [Pascal caches groups of units](pascal.md#incremental-builds).

```sh
triac --separate --time main.cpp physics.cpp sound.c -o app
```

The first build writes machine code and dependencies to `app.ftlc/`. Editing
`physics.cpp` recompiles one file. Editing a header rebuilds its users. With
source inputs and no archives, the driver skips an unchanged link and relinks
after an object or shared library changes. No background process is needed.
Use `--time=json` for rebuild counts and phase times or `--cache=off` to
force a rebuild.

The default mode allows cross-file inlining and can be faster on clean builds.
With one C or C++ source and no external link inputs, `--separate` caches the
executable. For optimized sources of at least 4 MiB without debug info, Triac
can reuse individual functions after inlining. Look for `functions_reused`
and `functions_generated` in the timing output.

For separate objects, pass `--separate` at both compile and link time.

```sh
triac --separate -c -MMD physics.cpp -o physics.o
ar rcs libphysics.a physics.o
triac --separate main.cpp sound.c -L. -lphysics -o app
```

- Rebuild manually managed objects and archives after changing compilers.
  Source objects, assembly, plugins and PGO cannot be mixed into a separate link.
  Pass constructor-only objects directly so archive selection cannot omit them.
- For CMake, start a new build directory with `"-DCMAKE_C_COMPILER=triac;--separate"`
  and `"-DCMAKE_CXX_COMPILER=triac;--separate"`.
- Compile each object with `-g` for names and source lines. Use a whole-program
  debug build for type information.

### Live editing on Apple silicon

`triac -w --live=physics.cpp unity.cpp -o app` keeps one translation unit in
memory. Name the source or an included file as the edit target. Wait for
`ftlc: 0`, save an edit and send a newline on stdin. Each response gives the
exit status. EOF ends the session. Changes outside supported function bodies
trigger a fresh build. This mode excludes dynamic libraries, debug info,
instrumentation and extra outputs.

## Speed

```sh
triac main.c                 # optimized: -O3 is the default
triac -O0 main.c             # no optimization; -g alone also picks -O0
triac -Os main.c             # smaller code
triac -j 8 main.c            # threads (default: one per core)
triac --cache main.c         # reuse unchanged compiles (FTLC_CACHE=1: always)
triac --pgo-train='{exe} input.txt' main.c   # profile-guided, in one step
triac --diff-opt main.c      # run at -O0 and -O3 and compare the output
triac --facts=facts.json main.c   # what the optimizer did, as JSON
```

- In native objects, `-fbuiltin` lets Triac assume standard behavior for `fma`, `sqrt`,
  `fabs`, `floor`, `ceil`, `trunc` and their float variants, plus `memcpy`, `memmove`,
  `memset`, `memcmp`, `strlen`, `strcmp` and `strncmp`. Leave it off for replacements.
  `-fno-builtin` cancels this option. Explicit `__builtin_*` calls can still inline.
- On AArch64 `-ffp-contract=fast` allows scalar multiply-adds to round once, even
  across statements. All whole-program inputs must opt in. `-frounding-math`
  disables contraction. Explicit FMA is unaffected.
- `-fno-exceptions` omits C++ unwind checks and cleanups, keeps ordinary destruction
  and rejects `throw` and `try`. Use it only when exceptions cannot cross those calls.
  `-fexceptions` restores the default.

`FTLC_CACHE_DIR` selects the shared cache for `--cache`, `triac run` and function
reuse. It defaults to `$XDG_CACHE_HOME/ftlc` or `~/.cache/ftlc`. The per-output
`.ftlc/` directory stays beside the executable.

Set `FTLC_CACHE_VERIFY=full` to recompile cache hits and stop on a mismatch.
This checks complete `--cache` results, `triac run` scripts and reused function
code. It leaves unchanged `--separate` units alone.

On Linux, `FTLC_UNIT_JOBS=4 triac -j8 -c a.c b.c c.c d.c` splits eight threads
across four concurrent compiles, largest first. This also works with
`-fsyntax-only`. Each compile needs its own memory. Diagnostics follow input
order. Standard input, duplicate output names or extra outputs (`-o` with
`-c`, `-MD`, `--fix`, `--plugin-out`) force the default of one source at a time.

### Optimizer report

`--facts=<file>` writes JSON at link time without changing the program.
The object contains `ftlc_facts` (format version), `opt` and `functions`.
Each entry includes the function's `name`, location (`at`), library flag
(`runtime`) and sizes (`ir_before`, `ir_after`, `code_bytes`). Inspect
`inlined`, `calls` and `loops` for inlining and vectorization decisions.
`may_throw`, `allocates` and `syscall` identify the relevant instruction or
call, or contain `null`.

## Language and target

```sh
triac -std=c17 main.c                    # C standard (default gnu23)
triac -std=c++26 main.cpp                # C++ is C++23; c++26 adds contracts
triac -I inc -D NAME=1 main.c            # headers from inc; define NAME as 1
triac -march=x86-64 main.c               # any x86-64 CPU (default: haswell)
triac -fsanitize=undefined main.c        # check for undefined behavior at run time
```

## Pascal

```sh
triac -Fusrc -Fiinclude main.dpr -o app
```

Pass one Pascal program and any [C and C++ source files](pascal.md#mixing-pascal-c-and-c).
Triac follows `uses` clauses to find units. See [Pascal](pascal.md) for
dialects, search paths and `--emit-cpp`.

## Warnings and diagnostics

```sh
triac -Wall -Wextra main.c       # more warnings
triac -Wno-sign-compare main.c   # one warning off, by the [-W...] name it prints
triac -Werror main.c             # warnings as errors
triac --fix main.c               # apply the suggested fixes, build nothing (--fix-dry-run: a diff)
triac --diagnostics-format=json main.c   # one JSON object per diagnostic
```

See [diagnostics](diagnostics.md) and [debug support by target](targets.md).
