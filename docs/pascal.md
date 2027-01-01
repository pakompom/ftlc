# Pascal

Triac’s experimental Pascal frontend supports a subset
of Delphi and Free Pascal on [Linux and Apple silicon](targets.md).
The runtime and [core units](../src/pascal/rtl/units) are built in.
Save this as `hello.pas` and run `triac run hello.pas`.

```pascal
program Hello;
uses SysUtils;
begin
  WriteLn(UpperCase('Hello, Pascal!'))
end.
```

## Building a project

Pass one Pascal program. Triac follows its `uses` clauses and searches unit
directories in command-line order. It reads `.pas`, `.pp`, `.p`, `.dpr`
and `.lpr` files as Pascal. Use `-x pascal` for other extensions.

```sh
triac -Fusrc -Fusrc/io -Fiinclude -dTRACE main.dpr -o app
triac -Mobjfpc --separate --time main.lpr -o app
triac -Wall -Werror -fsyntax-only main.pas
```

- `-Mdelphi` is the default. Select `-Mdelphiunicode`, `-Mobjfpc` (`-S2`),
  `-Mfpc` or a unit's `{$mode ...}` directive for another dialect.
  `-Sh` selects long strings and `-Sh-` selects `ShortString`. Long strings
  use `AnsiString` by default. DelphiUnicode and `{$modeswitch unicodestrings}`
  select `UnicodeString`, `WideChar` and `PWideChar` for long strings, `Char`
  and `PChar`.
- Triac reads quoted text as UTF-8. If a literal contains invalid UTF-8,
  Triac preserves its bytes unless a character code above 255 requires
  wide text. Use `-FcUTF8` or `{$codepage utf8}` to reject invalid UTF-8.
  Numeric escapes such as `#$FF` can still specify individual bytes.
- `-Fu` adds a unit directory, `-Fi` an include directory and `-I` both.
  Supply package sources with `-Fu` and their include files with `-Fi`.
  Triac reads Pascal sources directly. It cannot load FPC's compiled `.ppu` files.
- `-dNAME` and `-DNAME` define a conditional symbol. `-UNAME` removes it.
  Pascal symbols are case insensitive. Test `{$ifdef FTLPAS}` for this compiler.
  These switches affect project and package sources. Built-in units keep
  the target's CPU and operating system definitions.
- `--check-nil` checks Pascal pointer dereferences, object field accesses
  and indirect calls. With `SysUtils`, a nil access raises
  `EAccessViolation`. Otherwise it stops the program with runtime error 216.
  These checks are off by default. They cannot detect dangling pointers or
  catch general memory faults. Ordinary `try…except` works without this flag.
- Use [library options](command-line.md#libraries) for native dependencies.
  `-Fl` is equivalent to `-L`. Units can request shared libraries with
  `{$linklib name}` and macOS frameworks with `{$linkframework name}`.
  Pascal programs require exception handling and cannot produce a shared library.

The [optional packages](../packages) are ordinary source units. From the
repository root, use `-Fupackages/fcl-image` for `FPImage` and `FPWriteJPEG`,
`-Fupackages/zlib` for native zlib, `-Fupackages/vorbis -lvorbisfile` for
Vorbis, or `-Fupackages/darwin` for the macOS framework bindings.

You can also use package sources from a Free Pascal checkout. For example,
to use the Pascal implementation of zlib, pass its source directory for
both unit and include lookup.

```sh
triac -Mobjfpc -Fu"$FPCSRC/packages/paszlib/src" -Fi"$FPCSRC/packages/paszlib/src" main.pas
```

Choose one implementation of each unit. A source on the unit path takes
precedence over a built-in unit with the same name.

## Mixing Pascal, C and C++

List C and C++ source files alongside the Pascal program in any order.
The Pascal program supplies the entry point.

```sh
triac --separate -O3 main.lpr decoder.c renderer.cpp -o app
```

Use the C calling convention at the language boundary. For example,
`function Width: LongInt; cdecl; external name 'width';` can call a C
`int width(void)` or C++ `extern "C" int width(void)`. To call Pascal from
native code, export a `cdecl` routine with `public name 'symbol'`.

`-I`, `-D` and `-U` apply to both frontends. C and C++ macros retain their
case and values. Use `-d`, `-Fu` and `-Fi` for Pascal-only settings.

## Incremental builds

`--separate` caches groups of Pascal units and individual C and C++ files
in `<output>.ftlc/`. An unchanged build skips the frontend. A native-only
edit reuses the Pascal objects without reading the unit graph again.
After a Pascal edit, Triac reads declarations across the program and compiles
the affected groups in parallel. `--time=json` reports object counts and time
in the Pascal frontend.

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
- `{$I %NAME%}` reads the uppercase environment variable. Changes to a value
  used by a unit invalidate its cached input. The expanded value can appear
  in the executable.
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
  Pascal's. Using `Variant` loads `Variants` automatically. OLE automation
  calls are unsupported.
- Use `TypInfo` for published properties and `Rtti` for typed access to
  fields and properties. `TRttiContext.Create` selects published properties.
  `TRttiContext.Create(False)` follows the `{$RTTI}` visibility settings.
  Classes, records, fields and properties can carry custom attributes.
  Dynamic `Invoke` supports only parameterless static procedures.
- Call `SetJmp` directly. `LongJmp` skips cleanup, so avoid jumping across
  managed local variables or `try...finally` blocks.
- `CaptureBacktrace` follows frame pointers. Use `-fno-omit-frame-pointer`
  on Linux to keep frames in optimized builds.

## Inspecting generated code

Triac resolves Pascal types, layouts and overloads before passing generated
C++ to the optimizer in memory. To inspect the whole program and runtime,
use `triac --emit-cpp main.pas -o main.cpp` or omit `-o` for standard output.

For a comparison build with Clang or GCC, use C++23, the same native
libraries and `-ffp-contract=off -fwrapv -fno-delete-null-pointer-checks -fno-strict-aliasing`.
On macOS, if the linker rejects an unaligned pointer in a packed record,
pass `-Wl,-no_fixup_chains`.
