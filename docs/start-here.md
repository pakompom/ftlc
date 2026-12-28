# Start here

[Build this fork](build.md) and use the resulting `build/ftlc` wherever the examples say `ftlc`.

## First compile

```
$ cat hello.c
#include <stdio.h>
int main(void) { printf("hello\n"); }
$ ftlc hello.c
$ ./a.out
hello
```

C++ is the same: `ftlc -o app main.cpp util.cpp`.

## Run a file directly

```sh
ftlc run prog.c arg1 arg2
```

This compiles and runs it; an unchanged file is not compiled again. A file whose first line is
`#!/usr/bin/env -S ftlc run` runs as a script.

## Four things to know

- `ftlc` optimizes by default (as `-O3`). Use `-O0` (or `-g` alone) for a debug build.
- See [libraries](command-line.md#libraries) for dependencies and [incremental builds](command-line.md#incremental-builds)
  for multi-file edits.
- On x86-64 the programs it builds target Haswell (2013) by default: add `-march=x86-64` to run them on any
  x86-64 CPU.
- FTLC can be extended: a [plugin](plugins.md) turns a data file, a query or a small language into C++ while
  your program builds. Worth knowing before you pick libraries.

## Next

- [Command line](command-line.md)
- [How FTLC differs from GCC and Clang](differences.md): read before porting a project.
- [Diagnostics, warnings and fixes](diagnostics.md)
- [Library additions](library.md): FTLC's own headers and names, beyond the standard.
- [Targets](targets.md), [plugins](plugins.md), [upstream installer](install.md)
- [For coding agents](agents.md), [changes](changes.md)
