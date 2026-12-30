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

A conditional such as `{$if SizeOf(T) = 8}` depends on declarations. The
scanner keeps all its branches, and the parser chooses one when it gets
there. What directives in a branch do waits for that too, including symbols
that later conditionals test. Compiler switches are part of the tokens, so a
branch must restore those it changes.

The compiler lowers Pascal to C++ in memory, then uses FTLC for optimization,
native code generation and linking. The runtime and a subset of the Pascal
library are built in. The executable needs no Pascal toolchain. The
[`--emit-cpp` option](command-line.md#pascal) exposes the intermediate source
for inspection and independent comparisons.

Whole-program builds let the optimizer see across unit boundaries.
`--separate` groups units into native objects and keeps shared storage,
class tables and startup in one of them. When no input changed, the driver
reuses the program without running the frontend. Otherwise it proceeds as
follows:

1. Scan the program and bind the declarations of all units. Routine bodies
   are skipped.
2. Compute a key for each group and compare it with the existing object.
   Keys hash tokens, so comments and formatting do not matter. A unit
   depends on its own text, the interfaces it can see, and each routine of
   another unit whose name it mentions.
3. Bind and translate the bodies of the changed groups, in parallel worker
   processes, and compile them.

An object can contain copies of code from other units: `inline` routines,
methods of specialized generics and, at `-O2` and `-O3`, small storage
accessors. Automatic imports exclude routine calls, local state and virtual
methods, so they never pull private helpers along. A manifest beside the
object lists the copied routines and the private declarations and class
numbers they rely on. An edit to one of those rebuilds the object too.

This has consequences for the frontend. Generated names have to follow from
the declaration alone, not from the order of binding or of other units. A
type or method that comes into being while a body is bound belongs to every
object that asks for it, so its definition must be mergeable.

A generic declaration keeps its tokens. Each specialization binds them
again in a scope that holds the arguments, so constants, layouts, nested
types and overloads can depend on a parameter. Other names keep the meaning
they had at the declaration. A specialization has one identity per
declaration and argument list across units, and its generated names follow
from both. A generic that is never specialized is bound once with
independent arguments, which reports names that cannot exist and leaves
everything that depends on an argument to the specializations.

An anonymous routine that uses variables of the calls around it moves them
into a counted cell shared by all closures of that call. A variable declared
inside a loop is also one cell, as in Delphi. The receiver of a method
converted to a function reference is evaluated once, at the conversion.

Type information is a variable per type, named after the type, that every
object using it can define. The tables of classes describe published
properties only if the program uses the `TypInfo` unit.

An interface value holds the object behind it, not a pointer into it as in
Free Pascal. The table of the class maps each interface to its methods, or
to a property that supplies another object. An interface that an expression
only uses is released when its routine returns, as in Free Pascal, so
destructors run in the same order.

`Variant` is a type of the compiler, but its conversions and operators are
Pascal routines of the `Variants` unit. A program that mentions the type
loads that unit, whether it uses it or not. Methods called through a Variant
would need OLE automation and are rejected.

The library units are ordinary Pascal in `src/pascal/rtl/units`, including
`FGL` and `Generics.Collections`. They cover commonly used declarations, not
the complete Free Pascal or Delphi interfaces.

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
3. **Isolate unit changes.** Do work in proportion to the edit. A change to
   a body or a private helper should stay in its own object, and a change
   to an interface should reach only the units that use it. Whatever else
   affects an object goes into its key or its manifest.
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
