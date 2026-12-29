# Pascal in FTLPas

This is a working design. It describes the direction of the fork. Treat it as
open to revision as more programs run.

## Scope

Start with the Delphi dialect used by large Free Pascal applications on
64-bit desktops. Ordinary small programs and units should work without
project-specific setup. Let real source, small examples and observable
behavior guide the subset. General compatibility with every historical mode,
binary unit format and package in the Free Pascal distribution is outside
the initial goal.

The compiler should work on its own. It reads Pascal sources and includes,
brings its own runtime, and emits native programs with FTLC. Free Pascal
and Delphi are useful references for behavior. Neither belongs in the
build or execution path. Applications can still call native libraries.

## Shape of a build

Use a dedicated Pascal frontend. Track directives and source locations from
the start. Load units through their uses clauses, establish interfaces before
binding implementation bodies, and keep private names local. Common programs
have large cycles through implementation sections. Respect initialization
order and unwind finalization in reverse.

Keep Pascal types, scopes, storage and evaluation rules visible until they
are resolved. Initially lower to a small subset of C++ in memory inside
FTLC. This gives us its existing optimizations, native ABI support, executable
writers and runtime without a second toolchain or generated project on disk.
Measure where this costs us before replacing parts with direct IR lowering.

## Compatibility priorities

- Preserve record and class layouts, variant fields, sets, array bounds,
  method pointers and by-reference parameters. Code that reads raw memory
  makes these details observable.
- Distinguish managed strings, shared dynamic arrays and borrowed views.
  Define ownership across assignments, calls, exceptions and unit shutdown.
- Implement class dispatch, constructors, properties, nested routines and
  exception handling with Pascal semantics. Keep library behavior in a small
  embedded set of units wherever ordinary Pascal suffices.
- Keep legacy arithmetic and evaluation order selectable by directives.
  Rounding, integer widths and the order of calls can change a simulation
  even when a program builds and looks correct.
- Recognize native interfaces at the boundary. Keep application-specific
  graphics, audio and platform code out of the compiler.

## How to judge progress

Check results of small standalone programs, then real units and their
existing smoke tests, then complete applications. A successful parse,
a linked executable and matching runtime behavior are separate milestones.
Use small portable regressions for problems found in larger applications.
Report unsupported constructs at the Pascal source and avoid silently
substituting placeholder behavior.
