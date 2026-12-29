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

## How it builds today

The Pascal frontend scans one program and its units, keeping the source
location and active directives on each token. It reads interfaces before
implementations, which allows cyclic dependencies through implementation
sections. It owns Pascal types, layouts, name lookup and overload resolution.
The program initializes units in dependency order and finalizes them in
reverse order.

The compiler lowers Pascal to C++ in memory, then uses FTLC for optimization,
native code generation and linking. The runtime and a subset of the Pascal
library are built in. The executable needs no Pascal toolchain. The
[`--emit-cpp` option](command-line.md#pascal) exposes the intermediate source
for inspection and independent comparisons.

Whole-program builds let the optimizer see across unit boundaries.
`--separate` groups units into native objects, with shared storage and
startup in one object. Each group receives the public type declarations,
its own units' private declarations, and declarations needed by imported
inline bodies. Private layout changes therefore rebuild the owning group
and the storage/metadata object without invalidating unrelated groups.
At `-O2` and `-O3`, groups can also import small scalar storage accessors.
Changing an imported accessor rebuilds its callers. These automatic imports
exclude routine calls, local state and virtual methods, so they do not pull
private helper implementations into other groups. Pascal `inline` directives
and argument evaluation rules retain their existing meaning.
The driver tracks inputs and reuses an unchanged build
without running the frontend. A changed input still causes a pass over
the Pascal program. Object reuse and reuse of a bound Pascal unit are
different milestones.

Generic record, class and array declarations bind their type parameters in
Pascal scopes. Specializations substitute bound types and members, sharing one
type identity per declaration and argument list across units. Method bodies
retain the declaration's lexical scope and name visibility. Type constraints,
nested generic declarations, type-dependent declaration expressions and
absolute locals are unsupported in generic types. Ordinary expressions
in method bodies are resolved for each specialization.

The built-in `FGL` unit uses these same generic declarations. Its
`TFPGList<T>` supports indexed access, resizing, insertion, deletion,
lookup, extraction and live enumeration. Entries of class type are
non-owning. `IndexOf` uses element comparisons while `Extract` compares
stored representations. Equal strings can have different backing storage,
including separately evaluated literals. Sorting, raw list access and the
object-list and map families are outside this subset.

## Design priorities

1. **Resolve meaning before emission.** Bind names at their declaration
   point, including inside deferred bodies. Resolve access rights, overloads
   and property accessors in their Pascal scopes. A later declaration must
   never change which value an earlier routine reads.
2. **Keep a typed body for analysis.** Start with a routine at a time. Make
   values, storage, argument modes, control transfers and cleanup visible
   to source diagnostics and lowering. A borrowed address must retain the
   owner it depends on through its last use. Represent operand evaluation
   and rounding explicitly when the dialect makes them observable.
3. **Isolate unit changes.** Separate public identities from private
   declarations. Record dependencies on imported inline bodies, layout
   and dispatch tables, then reuse unchanged interfaces and bodies. An edit
   to a private helper should usually stay in its own object.
4. **Measure generated code.** Use direct calls and stack storage for
   nested routines whose environment cannot escape. Check loop overhead,
   cold exception paths and inlining against instruction counts, runtime,
   code size and compile cost. Compare both build modes with the same
   inputs. Compiling the exported source with another optimizer helps
   distinguish frontend costs from backend costs.

Keep the C++ backend boundary while this work proceeds. A direct path to
FTLC IR is worth considering when a measured cost survives improvements
to the shared optimizer and the Pascal representation. The first targets
for the typed body are control flow and storage. Expression lowering still
uses C++ fragments and will move over in stages.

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
