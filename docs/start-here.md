# First program

[Build the compiler](build.md) and [put it on your PATH](install.md),
or use `build/ftlc` in place of `ftlc` below.

Save this as `hello.c`.

```c
#include <stdio.h>
int main(void) { puts("hello"); }
```

```sh
ftlc hello.c -o hello
./hello
```

For C++, use a `.cpp` file. For [Pascal](pascal.md), pass the main program.
FTLC defaults to `-O3`. Use `-g` alone for an unoptimized debug build.

## Run directly

On Linux and Apple silicon, `ftlc run hello.c` builds and runs the program,
reusing the executable when its inputs are unchanged. Put program arguments
after the filename. For scripts, use `#!/usr/bin/env -S ftlc run` as the
first line.

## Guides

- [Command line](command-line.md) · [Diagnostics and fixes](diagnostics.md) · [Targets](targets.md)
- [Differences from GCC and Clang](differences.md) · [Library additions](library.md)
- [Plugins](plugins.md) · [Coding agents](agents.md) · [Upstream changes](changes.md)
