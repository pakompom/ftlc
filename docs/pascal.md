# Pascal

FTLPas is the experimental Pascal frontend in `ftlc`. It supports a subset
of Delphi and Free Pascal on [Linux and Apple silicon](targets.md).
The runtime and [library units](../src/pascal/rtl/units) are built in.
Save this as `hello.pas` and run `ftlc run hello.pas`.

```pascal
program Hello;
uses SysUtils;
begin
  WriteLn(UpperCase('Hello, Pascal!'))
end.
```

## Building a project

Pass one main program. FTLC follows its `uses` clauses and searches unit
directories in command-line order. It reads `.pas`, `.pp`, `.p`, `.dpr`
and `.lpr` files as Pascal. Use `-x pascal` for other extensions.

```sh
ftlc -Fusrc -Fusrc/io -Fiinclude -dTRACE main.dpr -o app
ftlc -Mobjfpc --separate --time main.lpr -o app
ftlc -Wall -Werror -fsyntax-only main.pas
```

- `-Mdelphi` is the default. Use `-Mobjfpc`, `-Mfpc` or a unit's `{$mode ...}`
  directive to select dialect features. Source files use UTF-8 (`-FcUTF8`).
- `-Fu` adds a unit directory, `-Fi` an include directory and `-I` both.
- `-dNAME` and `-DNAME` define a conditional symbol. `-UNAME` removes it.
  Names are case insensitive. Test `{$ifdef FTLPAS}` for this compiler.
- Use [library options](command-line.md#libraries) for native dependencies.
  The Pascal driver accepts no additional C or C++ sources. It requires
  exception handling and cannot produce a shared library.

## Incremental builds

`--separate` caches groups of units in `<output>.ftlc/`. An unchanged build
skips the frontend. After an edit, FTLC reads declarations across the program
and compiles only the affected groups, in parallel. `--time=json` reports
object counts and time in the Pascal frontend.

Each group depends on its tokens and visible interfaces, so changes to
comments or formatting alone can reuse the object. A group can also copy
inline routines, generic methods and, at `-O2` or `-O3`, small accessors
from other units. The [dependency tracker](../src/pascal/keys.cpp) records
these imports so a change to a copied body rebuilds its callers. Group
zero owns shared storage, class tables and startup code.

`--separate -c` produces one native object for the program. Individual units
are source dependencies, with no separate binary unit format.

## Compatibility

- For `{$if}` and `{$elseif}`, `FPC_VERSION`, `FPC_RELEASE`, `FPC_PATCH` and
  `FPC_FULLVERSION` evaluate to 3, 3, 1 and 30301. These values select
  source branches. Library coverage varies by unit.
- The parser defers conditions such as `{$if SizeOf(T) = 8}` until it knows
  the type. Restore any compiler switches changed inside such a branch.
- `{$R file.res}` embeds compiled Win32 resources from the source directory
  or a `-Fi` directory. `{$R *.res}` uses the module name and allows a missing
  file. Read resources by name or ID with `Classes.TResourceStream`.
- Unit interfaces are read before implementations, so implementation sections
  can refer to each other. Units initialize in dependency order and finalize
  in reverse. Generic specializations share an identity across units.
- Closures from the same call share captured variables, including variables
  declared inside loops. Converting a method to a function reference
  evaluates its receiver once.
- Interface values hold the object itself. Their layout differs from Free
  Pascal's. Published property metadata requires `TypInfo`. Using `Variant`
  loads `Variants` automatically. OLE automation calls are unsupported.

## Inspecting generated code

FTLC resolves Pascal types, layouts and overloads before passing generated
C++ to the optimizer in memory. To inspect the whole program and runtime,
use `ftlc --emit-cpp main.pas -o main.cpp` or omit `-o` for standard output.

For a comparison build with GNU C++23, use the same native libraries and
`-ffp-contract=off -fwrapv -fno-delete-null-pointer-checks -fno-strict-aliasing`.
