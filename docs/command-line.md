# Command line

```sh
ftlc [options] <file.c|file.cpp|file.o>...
ftlc run [options] <file> [args]...      # several files: ftlc run <files>... -- [args]...
ftlc upgrade [<version>] [--check] [--force]
ftlc help [<topic>]
```

Options follow GCC's spelling, so most build systems work with `CC=ftlc CXX=ftlc`. `ftlc help all` lists the main
ones.

## Output

```sh
ftlc -o app main.c util.c   # an executable (default name: a.out)
ftlc -pie -o app main.c     # Linux: a static PIE, loaded at a random address
ftlc -c util.c              # an object, for a later ftlc link only
ftlc -S main.c              # writes main.s, an assembly listing for reading (needs objdump)
ftlc -E main.c              # preprocess only
ftlc -MD -MF dep.d main.c   # make dependencies (also -MMD -MT -MP)
```

`-lm`, `-lpthread`, `-lstdc++` use the bundled runtime. For other libraries, add their
sources, an FTLC archive or a [Linux shared library](#linux-shared-libraries).
On [Apple silicon](targets/a64-macos.md) this fork also accepts
`-Ldir -lname`, `-Fdir -framework Name`, and paths to dylibs, framework binaries and SDK
`.tbd` files. Use `-iframework dir` for headers alone. `-isysroot dir` selects the SDK
and takes precedence over `SDKROOT`. Pass runtime paths with `-Wl,-rpath,path` or
`-Xlinker -rpath -Xlinker path`. Dynamic linking is unavailable in `--live` sessions.

By default an object file (`-c`) and an archive of them hold the source text, absolute paths and the `-D` definitions:
treat them as source; only `ftlc` can link them. To share a program without its source, ship the linked executable.

For `#embed` and `__has_embed`, add resource directories with `--embed-directory assets`.
FTLC searches these in command-line order after the normal include paths. Each source object
retains its own search order. The compiler cache tracks missing candidates too, so adding a
file in an earlier directory can invalidate a result. A make depfile only lists files found.

## Linux shared libraries

On x86-64 and arm64 Linux, both build modes can call C interfaces in ELF
shared libraries. Install the development packages for the headers and
the unversioned `.so` search names. For an SDL2 and OpenGL program, run

```sh
ftlc -O3 main.cpp renderer.cpp $(pkg-config --cflags --libs sdl2 gl) -o game
ftlc --separate -O3 --time main.cpp renderer.cpp $(pkg-config --cflags --libs sdl2 gl) -o game
ftlc --separate main.c -Llib -lengine -Wl,-rpath,'$ORIGIN/lib' -o app
```

FTLC keeps its bundled standard headers. For other headers a native build
also searches `/usr/local/include`, the target's multiarch include directory
and `/usr/include`. Use `-nostdinc` to skip this fallback. Use `-L` for
link-time lookup, and `-Wl,-rpath,...` for the loader's RUNPATH. Direct paths
such as `./libengine.so.1` work too. A library's SONAME takes precedence.

The linker reads the library's dynamic symbol table and resolves references
after selecting definitions from the program and FTLC archives. It emits
the ELF executable directly. The system loader initializes shared libraries
and thread-local storage. Link with `-ldl` for `dlopen` and `dlsym` when no
other shared library is needed. Use `-static` to require a standalone link.
For a position-independent executable use `-pie`. If compiling separate
objects first, pass `-fPIE`, `-fPIC` or `-pie` to each `--separate -c` command.

The hosted runtime targets glibc 2.34 or newer. Use ordinary C arguments,
plain records and callbacks. Keep C++ objects, exceptions, `FILE *`, allocator
ownership, pthread handles and `va_list` within their originating runtime.
Outgoing variadic calls support promoted scalar arguments up to eight bytes.
Do not pass a variadic FTLC callback to host code. Importing another library's
TLS variables or protected data, GNU linker scripts, foreign object files and
producing shared libraries are unsupported.

## Incremental builds

On Linux and arm64 macOS, repeat the same command after each edit to a multi-file program.

```sh
ftlc --separate -O3 -j 10 --time main.cpp physics.cpp sound.c -o app
```

Each invocation starts a fresh process. For several sources, the first build writes optimized objects
and a dependency graph to `app.ftlc/`. Later builds check source files, headers, include search results
and compilation options. A source-only command with unchanged inputs and output skips linking too.
Replacing a shared library at the same path or switching its symlink triggers a relink without rebuilding callers.
One changed file gets all the compiler workers. On large source-only links the reader resolves names in
unchanged objects during compilation. Input order still determines which weak definition wins and
the order of equal-priority initializers. A changed header rebuilds its users in parallel.

Use this mode for edits confined to a few files. Separate units cannot inline through one another.
The default whole-program build can be faster on a clean tree or after a widely included header changes.
With just one source and no external link inputs, `--separate` uses ordinary whole-program compilation
and remembers the executable. Bundled libraries such as `-lm` and `-lpthread` still allow this.
An explicit `-c` produces a relocatable FTLC object.

For sources of at least 4 MiB, `--separate` can also reuse individual functions, including with `-c`.
This applies at full or size optimization (for example `-O3` or `-Os`) without debug information.
The compiler parses the changed file and runs interprocedural optimization, including inlining,
before looking up function code. A hit skips the remaining local passes and code generation.
The linker resolves addresses again for this build. Use `FTLC_CACHE_DIR` to select the function
cache directory. `--cache=off` forces recompilation.

For a source link, `--time=json` reports the number of files compiled and seconds spent checking
inputs, compiling, loading objects and linking. Work overlapped with compilation is included in
the compile time. With `-c`, it reports compiler phase times. On a single-file rebuild using the
function cache, `functions_reused` and `functions_generated` count eligible functions.

For an existing build system, use `--separate` for both compilation and linking.

```sh
ftlc --separate -c -MMD physics.cpp -o physics.o
ar rcs libphysics.a physics.o
ftlc --separate main.cpp sound.c -L. -lphysics -o app
```

For CMake, use a fresh build directory with `"-DCMAKE_C_COMPILER=ftlc;--separate"` and
`"-DCMAKE_CXX_COMPILER=ftlc;--separate"`. GNU and Apple `ar` can store these objects.
Only FTLC's separate linker understands their code and relocations. Build all members with the same
compiler. Ordinary FTLC source objects, other compilers' objects and archives, assembly, plugins and PGO are unsupported.
`-g` keeps function and global names and source line tables. Type information is
available in whole-program builds.

After upgrading the compiler, rebuild separately managed `.o` files and archives. The driver
invalidates its own cache automatically. Separate objects have target-specific
format tags. The linker rejects incompatible versions and targets.
Archive members are selected by symbol references. Pass a constructor-only object directly
if it must always participate in startup.

Project definitions of public C functions such as `getopt_long` and `strnlen` take precedence over
the bundled runtime. This applies to ordinary calls, including dynamic `printf` and `scanf` formats.
FTLC can expand literal formats directly into operations with no public function call. Replacing
`printf` therefore cannot intercept every formatted write.

On AArch64 and x86-64, explicit builtins such as `__builtin_fmaf` and small constant-size
`__builtin_memcpy` calls can compile directly to instructions in either mode.
On x86-64 the chosen CPU must support the operation. For native objects,
including builds that link a shared library, `-fbuiltin` also lets FTLC
assume standard behavior for ordinary calls to `fma`, `sqrt`, `fabs`, `floor`,
`ceil`, `trunc` and their float variants, plus `memcpy`, `memmove`, `memset`,
`memcmp`, `strlen`, `strcmp` and `strncmp`. Leave it off if another object
replaces these functions. `-fno-builtin` cancels this option. It does not
disable explicit builtins or inlining of known whole-program definitions.

C++ exception handling is enabled by default. In separate builds, a call into
another object may throw even when the caller contains no `throw` or `catch`.
Use `-fno-exceptions` when exceptions cannot cross those calls. FTLC omits
exception checks and unwind cleanups, keeps normal destruction, rejects
explicit `throw` and `try`, and disables the exception feature macros.
`-fexceptions` restores the default. Whole-program builds use exception
handling if any C++ input requires it.

Global C++ allocation and deallocation replacements can live in another source or archive.
The native linker resolves them even for callers that only saw the implicit declarations.
When a project supplies `malloc` and `free`, its allocator also serves the bundled library.
The object defining `malloc` supplies the matching storage routines at link time. Adding or removing
that object does not require recompiling current callers. Rebuild pre-upgrade objects and archives
so their old allocation code cannot bypass that choice.

On arm64 macOS, an experimental session can keep a completed unity parse in memory.

```sh
ftlc -w -O3 --live=physics.cpp unity.cpp -o app
```

Use the path as seen by the compiler, either the main source or a file it includes. Wait for
`ftlc: 0` on stdout, save a change and send a newline on stdin. Each response gives the build exit
status. EOF closes the session. Ordinary function or out-of-class method edits reuse the parser and
regenerate the edited bodies and affected callers. Changes to other files, declarations or unsupported
bodies start a fresh build. The session needs one C or C++ input and `-w`, without debug information,
instrumentation or extra outputs.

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

On Linux, `FTLC_UNIT_JOBS=4 ftlc -j8 -c a.c b.c c.c d.c` compiles up to four of the sources at once (largest
first), each with its share of the threads (here two); `-fsyntax-only` too. The default is one source at a time.
Diagnostics show in the order the command names the sources, and the exit status is the worst. Each source
compiling at once takes its own memory. A command that writes other files (`-o` with `-c`, `-MD`, `--fix`,
`--plugin-out`), reads standard input or names one object twice (`a/x.c b/x.c`) compiles one source at a time.

`-g` adds debug information. On x86-64 Linux at `-O0`, gdb stops at a function or a `file:line`, `bt` shows
names and lines, and locals, arguments and class members print; library types such as `std::string` show their
raw fields.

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

```sh
ftlc upgrade                    # install the newest release (x86-64 or arm64 Linux, macOS on Apple silicon)
ftlc upgrade --check            # only say whether there is one
```

`ftlc upgrade <version>` installs that release, newer or older. `--force` reinstalls this version, or installs
the latest release when it is older than this one.
