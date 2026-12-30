# Command line

```sh
ftlc [options] <file.c|file.cpp|file.o>...
ftlc run [options] <file> [args]...      # several files: ftlc run <files>... -- [args]...
ftlc upgrade [<version>] [--check] [--force]
ftlc help [<topic>]
```

Options follow GCC's spelling, so most build systems work with `CC=ftlc CXX=ftlc`. `ftlc help all` lists the main
ones.

## Pascal

The Pascal frontend is available on x86-64 and arm64 Linux and arm64 macOS.
Pass one main program with a `.pas`, `.pp`, `.p`, `.dpr` or `.lpr`
extension. Use `-x pascal` for another extension. The compiler follows
the program's `uses` clauses. Supply unit directories in search order.
Use library flags for native dependencies. A Pascal invocation accepts
one program, without additional C or C++ source files.

```sh
ftlc run hello.pas
ftlc -Mdelphi -Fusrc -Fusrc/io -Fiinclude -dTRACE -O3 main.dpr -o app
ftlc -Mobjfpc --separate --time main.lpr -o app
ftlc -Wall -Werror -fsyntax-only main.pas
ftlc --emit-cpp main.pas -o main.cpp
```

- `-Mdelphi` is the default. `-Mobjfpc` and `-Mfpc` select supported
  dialect differences. A unit can set its own mode with `{$mode ...}`.
  The [Pascal design notes](pascal.md) describe the compatibility goals.
- `-Fu` adds a unit directory, `-Fi` an include directory and `-I` both.
  `-dNAME` or `-DNAME` defines a conditional symbol and `-UNAME` undefines
  it. Names are case insensitive. Use UTF-8 source with `-FcUTF8`.
- Conditional compilation targets the FPC 3.3.1 dialect. In `{$if}` and
  `{$elseif}`, `FPC_VERSION`, `FPC_RELEASE`, `FPC_PATCH` and `FPC_FULLVERSION`
  evaluate to 3, 3, 1 and 30301. This compatibility level selects source
  branches. Support for individual language and library features varies.
  Use `{$ifdef FTLPAS}` to identify this compiler.
- `{$R file.res}` embeds compiled Win32 resources in the executable.
  `Classes.TResourceStream` reads them by name or ID. The compiler looks
  beside the source and in `-Fi` directories. `{$R *.res}` uses the
  module's basename and allows the default file to be absent. Compile
  resource scripts to `.res` before using them here.
- `--separate` caches groups of Pascal units under `<output>.ftlc`.
  `--time=json` reports native object counts and time in the Pascal
  frontend. A one-program `--separate -c` produces one native object.
  Standalone Pascal unit files are not binary inputs to later builds.
- `--emit-cpp` writes the whole program and runtime as a single C++ source
  file. Omit `-o` for standard output. Native dependencies still need
  their link options. To compare against a host compiler, use GNU C++23
  with `-ffp-contract=off -fwrapv -fno-delete-null-pointer-checks
  -fno-strict-aliasing`. Host compiler and runtime behavior can differ.

## Output

```sh
ftlc -o app main.c util.c   # an executable (default name: a.out)
ftlc -pie -o app main.c     # Linux position-independent executable
ftlc -c util.c              # an object, for a later ftlc link only
ftlc -S main.c              # writes main.s, an assembly listing for reading (needs objdump)
ftlc -E main.c              # preprocess only
ftlc -MD -MF dep.d main.c   # make dependencies (also -MMD -MT -MP)
```

By default `-c` preserves source text, absolute paths and `-D` definitions for a later
whole-program link. Treat these objects and their archives as source. To distribute
a program without its sources, ship the executable.

For `#embed` and `__has_embed`, add resource directories with `--embed-directory assets`.
FTLC searches these in command-line order after the normal include paths. Each source object
retains its own search order. The compiler cache tracks missing candidates too, so adding a
file in an earlier directory can invalidate a result. A make depfile only lists files found.

## Libraries

`-lm`, `-lpthread` and `-lstdc++` use the bundled runtime. Compile other static
dependencies from source or use FTLC objects and archives. FTLC cannot link
another compiler's objects or static archives.

On Linux and Apple silicon, both build modes can call C interfaces in shared
libraries. Use `-Ldir -lname` or pass a library path. Add runtime search paths
with `-Wl,-rpath,path` or `-Xlinker -rpath -Xlinker path`.

Use C linkage, plain records and callbacks with matching types. Callbacks can
run on library threads. Keep C++ objects, exceptions, `FILE *`, pthread handles
and `va_list` within their originating runtime. Release memory with the library
that allocated it. FTLC cannot import another library's thread-local variables.

### Linux shared libraries

On x86-64 and arm64, dynamic linking requires glibc 2.34 or newer. Install
development packages for headers and unversioned `.so` names.

```sh
ftlc main.cpp renderer.cpp $(pkg-config --cflags --libs sdl2 gl) -o game
ftlc --separate main.c -Llib -lengine -Wl,-rpath,'$ORIGIN/lib' -o app
```

- Native builds search the distribution's include directories for headers outside
  FTLC's standard library. `-nostdinc` skips this search.
- Use `-ldl` for `dlopen` and `dlsym` if no other shared library is linked.
  The loader uses the library's SONAME when present. Override the default
  glibc loader with `-Wl,--dynamic-linker,/path/to/ld-linux.so`.
- Without a shared library the executable is static. Use `-static` to require this.
  Request a position-independent executable with `-pie` or `-static-pie`.
  Compile every separate object for that link with `-fPIE`, `-fPIC` or `-pie`.
- Outgoing variadic calls support promoted scalar arguments up to eight bytes.
  Variadic callbacks, protected data imports and GNU linker scripts are unsupported.

### Apple silicon

```sh
ftlc main.cpp -I"$(brew --prefix sdl3)/include" -L"$(brew --prefix sdl3)/lib" -lSDL3 -framework OpenGL -o game
ftlc --separate -dynamiclib api.cpp impl.cpp -install_name @rpath/libexample.dylib -o libexample.dylib
ftlc -fblocks -std=c++20 -Imetal-cpp compute.cpp -framework Metal -framework Foundation -lobjc -o compute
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

```sh
ftlc --separate --time main.cpp physics.cpp sound.c -o app
```

The first build writes machine code and dependencies to `app.ftlc/`. Editing
`physics.cpp` recompiles one file. Editing a header rebuilds its users. With
source inputs and no archives, the driver skips an unchanged link and relinks
after an object or shared library changes. No background process is needed.
Use `--time=json` for rebuild counts and phase times or `--cache=off` to
force a rebuild.

The default mode allows cross-file inlining and can be faster on clean builds.
With one source and no external link inputs, `--separate` caches a whole-program
executable. For optimized sources of at least 4 MiB without debug info, FTLC can
reuse individual functions after inlining. `FTLC_CACHE_DIR` selects that cache.
Look for `functions_reused` and `functions_generated` in the timing output.

For separate objects, pass `--separate` at both compile and link time.

```sh
ftlc --separate -c -MMD physics.cpp -o physics.o
ar rcs libphysics.a physics.o
ftlc --separate main.cpp sound.c -L. -lphysics -o app
```

- Rebuild manually managed objects and archives after changing compilers.
  Source objects, assembly, plugins and PGO cannot be mixed into a separate link.
  Pass constructor-only objects directly so archive selection cannot omit them.
- For CMake, start a new build directory with `"-DCMAKE_C_COMPILER=ftlc;--separate"`
  and `"-DCMAKE_CXX_COMPILER=ftlc;--separate"`.
- Compile each object with `-g` for names and source lines. Use a whole-program
  debug build for type information.

### Live editing on Apple silicon

`ftlc -w --live=physics.cpp unity.cpp -o app` keeps one translation unit in
memory. Name the source or an included file as the edit target. Wait for
`ftlc: 0`, save an edit and send a newline on stdin. Each response gives the
exit status. EOF ends the session. Changes outside supported function bodies
trigger a fresh build. This mode excludes dynamic libraries, debug info,
instrumentation and extra outputs.

## Speed

```sh
ftlc main.c                 # optimized: -O3 is the default
ftlc -O0 main.c             # no optimization; -g alone also picks -O0
ftlc -Os main.c             # smaller code
ftlc -j 8 main.c            # threads (default: one per core)
ftlc --cache main.c         # reuse unchanged compiles (FTLC_CACHE=1: always)
ftlc --pgo-train='{exe} input.txt' main.c   # profile-guided, in one step
ftlc --diff-opt main.c      # run at -O0 and -O3 and compare the output
ftlc --facts=facts.json main.c   # what the optimizer did, as JSON
```

- In native objects, `-fbuiltin` lets FTLC assume standard behavior for `fma`, `sqrt`,
  `fabs`, `floor`, `ceil`, `trunc` and their float variants, plus `memcpy`, `memmove`,
  `memset`, `memcmp`, `strlen`, `strcmp` and `strncmp`. Leave it off for replacements.
  `-fno-builtin` cancels this option. Explicit `__builtin_*` calls can still inline.
- On AArch64 `-ffp-contract=fast` allows scalar multiply-adds to round once, even
  across statements. All whole-program inputs must opt in. `-frounding-math`
  disables contraction. Explicit FMA is unaffected.
- `-fno-exceptions` omits C++ unwind checks and cleanups, keeps ordinary destruction
  and rejects `throw` and `try`. Use it only when exceptions cannot cross those calls.
  `-fexceptions` restores the default.

On Linux, `FTLC_UNIT_JOBS=4 ftlc -j8 -c a.c b.c c.c d.c` compiles up to four of the sources at once (largest
first), each with its share of the threads (here two); `-fsyntax-only` too. The default is one source at a time.
Diagnostics show in the order the command names the sources, and the exit status is the worst. Each source
compiling at once takes its own memory. A command that writes other files (`-o` with `-c`, `-MD`, `--fix`,
`--plugin-out`), reads standard input or names one object twice (`a/x.c b/x.c`) compiles one source at a time.

See [targets](targets.md) for the debug information available with `-g` on each platform.

`--facts=<file>` writes one JSON object, `{"ftlc_facts": 1, "opt": 3, "functions": [...]}`, with an entry for
each function in the program: its `name`, where it is defined (`at`, as `file:line`), its size before and after
optimization (`ir_before`, `ir_after`) and in machine code (`code_bytes`), the calls it inlined (`inlined`), the
calls left and why each was not inlined (`calls`, e.g. `"callee too large (76 > 60 IR instructions)"`), its loops
and whether each was vectorized, or why not (`loops`), and whether it may throw, allocate or make a system call
(`may_throw`, `allocates`, `syscall`: `null`, or the call or instruction that does). `runtime` is `true` for the
standard library's own functions. The program is the same as without `--facts`. The file is written at the link:
with `-c` there is nothing to write.

## Language and target

```sh
ftlc -std=c17 main.c                    # C standard (default gnu23)
ftlc -std=c++26 main.cpp                # C++ is C++23; c++26 adds contracts
ftlc -I inc -D NAME=1 main.c            # headers from inc; define NAME as 1
ftlc -march=x86-64 main.c               # any x86-64 CPU (default: haswell)
ftlc -fsanitize=undefined main.c        # check for undefined behavior at run time
```

## Warnings and diagnostics

```sh
ftlc -Wall -Wextra main.c       # more warnings
ftlc -Wno-sign-compare main.c   # one warning off, by the [-W...] name it prints
ftlc -Werror main.c             # warnings as errors
ftlc --fix main.c               # apply the suggested fixes, build nothing (--fix-dry-run: a diff)
ftlc --diagnostics-format=json main.c   # one JSON object per diagnostic
```

See [diagnostics](diagnostics.md).

## Other commands

For `ftlc upgrade` and `--check`, see [installing upstream FTLC](install.md).
