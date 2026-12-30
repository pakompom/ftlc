# First program

[Build the compiler](build.md) and [put it on your PATH](install.md),
or use `build/triac` in place of `triac` below.

Save this as `hello.c`.

```c
#include <stdio.h>
int main(void) { puts("hello"); }
```

```sh
triac hello.c -o hello
./hello
```

For C++, use a `.cpp` file. For [Pascal](pascal.md), pass the main program.
Triac defaults to `-O3`. Use `-g` alone for an unoptimized debug build.

## Run directly

On Linux and Apple silicon, `triac run hello.c` builds and runs the program,
reusing the executable when its inputs are unchanged. Put program arguments
after the filename. For scripts, use `#!/usr/bin/env -S triac run` as the
first line.

## Guides

- [Command line](command-line.md) · [Diagnostics and fixes](diagnostics.md) · [Targets](targets.md)
- [Differences from GCC and Clang](differences.md) · [Library additions](library.md) · [Shared libraries](shared-libraries.md)
- [Plugins](plugins.md) · [Coding agents](agents.md) · [Upstream changes](changes/)
