# Loading libraries at runtime

Use `<dlfcn.h>` to open a library and call its C functions. For libraries
known at build time, see [linking and ownership rules](command-line.md#libraries).

This program takes the path to a library that exports `int version(void)`.

```c
#include <dlfcn.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    void *lib = dlopen(argv[1], RTLD_NOW);
    if (!lib) { puts(dlerror()); return 1; }
    int (*version)(void) = (int (*)(void))dlsym(lib, "version");
    if (version) printf("%d\n", version());
    else puts(dlerror());
    dlclose(lib);
    return version ? 0 : 1;
}
```

On Linux, build with `triac -fdlopen -pie main.c -o app`. Linking a shared
library or using `-ldl` also enables loading. Both build modes remember
`-fdlopen` in objects made with `-c`. At link time, `-fno-dlopen` cancels that
request. `-static` also cancels it and conflicts with an explicit `-fdlopen`.
A static executable or WebAssembly module returns null from `dlopen` and
sets a diagnostic for `dlerror`.

On macOS and Windows, use `triac main.c -o app`. macOS uses dyld. Windows
searches the executable's directory, System32 and directories added with
`AddDllDirectory`. Use a path such as `./plugin.dll` for the working directory.
Declare a DLL's 32-bit `long` as `int32_t` in Triac.

## Callbacks

Linux and macOS pass native function pointers. The builtin
`__builtin_ftl_callback(fn)` accepts a function pointer and preserves its
address on these targets.

On Windows, Triac converts typed callback arguments at the call site.
Use `__builtin_ftl_callback(fn)` yourself when passing the callback inside a
struct or as a `void *`. Use scalar and pointer arguments and results for DLL
calls and callbacks. Variadic callbacks are unsupported.

Finish all calls and unregister callbacks before closing the library.
