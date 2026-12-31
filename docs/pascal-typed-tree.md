# The Pascal expression tree

The Pascal frontend resolves names, types, overloads and conversions before
it chooses where to store intermediate values. The scheduler makes evaluation
order explicit once the binder has seen the entire routine. Triac then uses
its existing C++ frontend, IR and optimizer.

## Overview

The writer can emit C++ for the whole program (`--emit-cpp`). In a normal
whole build it passes common expressions directly to the C++ frontend and
emits the surrounding statements as text. Separate builds use text for each
group of units.

The measurements below use two programs. A has 324 units and 10,490 routines.
B has 224 units and 6,370 routines.

| File | Contents |
| --- | --- |
| `code.h`, `code.cpp` | nodes, their builders and the writer |
| `schedule.h`, `schedule.cpp` | evaluation order and temporaries |
| `lower.cpp` | schedules, then writes the statements of a routine |
| `tree.cpp` | builds C++ expressions directly from Pascal nodes |
| `groups.cpp` | splits a program into pieces or separate objects |
| `units.cpp` | streams output from the binder to the parser |

## Nodes

- A node is 32 bytes plus its operands and never changes, so expressions share
  nodes instead of copying text. Conversions and runtime calls are explicit.
- A `Place` holds the read and write forms of a location, such as `[]` and
  `.write()` on a string. The enclosing operation selects the form.
- An operand is shared only through the two forms of a `Place` or through a
  `Slot`. Anything that visits expressions must follow one form and enter a
  slot once, or nested expressions take exponential time.
- Only the writer adds parentheses, from the precedence of each node.
- A routine owns its nodes until binding and scheduling finish. Nested
  bindings release storage in reverse order. Constants use `Stored` to copy
  scheduled nodes into permanent storage. Each piece owns a separate copy of
  the expressions the C++ frontend will read.
- `Splice` combines C++ fragments and operands for syntax such as lambdas
  and record initializers.
- The Pascal type of an expression isn't always its C++ type. PC24 helpers
  return `float` for an `Extended`. Only conversions and numbers record their
  exact C++ type. An assignment can also supply the target type implicitly.

### Facts

Builders record local properties and propagate effects from the operands.
A slot's effects count once, where the enclosing `Order` or `Join` evaluates it.

| Fact | Meaning |
| --- | --- |
| `Acts` | Can change state or run Pascal code. The default for calls and methods. |
| `Raises` | Can raise an exception without changing state, as in a range check. |
| `Stored` | Refers to storage that another operation can modify or release. |
| `Split` | Reads and writes use different code. |
| `Kept` | Requires a routine-local temporary. Invalid in a constant expression. |
| `TextOnly` | Contains syntax the C++ parser must read. |
| `Pending` | Needs scheduling or a choice between reading and writing. |

Use `cpp::compute` and `cpp::query` for helpers whose only effects come from
their operands. Use `cpp::checked` when the helper itself can raise. An
implicit conversion can invoke a user-defined operator or an interface's
`_AddRef`. Bind conversions before deciding whether operands need ordering,
including the elements of bracketed lists.

A local is *confined* while only its own routine can change it. Taking its
address, passing it by reference or capturing it in another routine can
expose it. `cpp::expose` follows a field or array element back to its storage.
This also matters for fixed arrays and short strings, whose data lives inside
the variable.

Builds with `FTL_CHECKED` check for references to confined variables, missing
effects on calls, unexpected reference results and unscheduled nodes.

## Lifetimes

Most temporaries last through the expression. `Parser::keep` moves a value to
a slot in the enclosing routine when a pointer can outlive that expression
or destruction can run Pascal code. Each source occurrence has one slot.
Reevaluating it in a loop replaces the previous value.

Examples include the string behind `PAnsiChar(A + B)`, a returned array whose
elements are addressed, and a record with a finalizer. If a call can return a
pointer directly or through a `var` or `out` argument, its temporary receiver
and arguments may also need slots. An open-array constructor only provides
storage for the duration of the call. This analysis does not detect a callee
saving a pointer elsewhere. Finalizer counts and ordering can differ from FPC.

A reference to a field or element can outlive the temporary that owns it.
The scheduler copies such a value when the owner would expire. A value
parameter's finalizer can also change the assignment target, so the call
and its cleanup must finish before the assignment.

## Evaluation order

The binder lists operands in evaluation order as slots of an `Order`.
`body::schedule` substitutes each slot with its value or a temporary. It
skips subtrees without `Pending`. Two operands interfere if

- both act or raise, or
- one acts and the other reads something it could change. A read of confined
  variables is safe unless the acting operand uses them.

String `+` and `Concat` both produce joins. The scheduler flattens them once.
For two operands, FPC reads a simple left variable last and evaluates a pair
of calls right to left. Longer joins run left to right. The runtime borrows
character buffers, so the scheduler saves a string if a later operand could
invalidate it. An `Append` can reuse the destination buffer in `S := S + X`.

With `{$delphiorder on}`, operand order depends on estimated register pressure
(`Demand`) and which inline results must be saved early (`PreparedCall`).
The binder considers an inline body only if it precedes the call in source
order (`Compiler::follows`).

The object cache records relevant declaration and body order, including
operators that have no identifier at the call site. A callee can affect order
through a wrapper even when neither body is copied into the caller's object.

## Simplification

A narrow join of ASCII literals and integers can produce UTF-16 directly when
converted to a wide string. This avoids allocating an intermediate string
and converting its contents at runtime.

An earlier experiment called methods directly when only one class provided an
implementation. It saved about 0.5% at runtime in one program and broke another
that cast objects between unrelated classes with compatible method slots.

## Pieces

The binder emits types, prototypes, literals and type information before the
routines that use them. It sends roughly 128 KiB of generated text at a time.
Class tables, class tests and `main` come last, once class numbers are final.

- A published piece owns its text and trees until parsing finishes. Later
  inlining can still refer to earlier trees. The binder must leave published
  type and symbol names unchanged.
- Library selection sees only the first piece. `Pascal::library_names` lists
  additional library declarations needed by generated bodies.
- The parser requests the next piece at EOF. With multiple jobs, the binder
  runs on a worker that the stream joins on completion or cancellation.
  With `-j1`, binding finishes before parsing starts.
- The binder queues diagnostics for the main thread. Use `warns()` and
  `failed()` on the binder thread.
- The Pascal phase in `--time=json` measures startup and time spent waiting
  for pieces. Overlapping work is counted once. Use `-v` for binder timings.

## Direct expressions

In whole builds the writer emits a one-token reference (`\x01` followed by
an index) for an eligible expression. It copies the nodes and records the
string literals they reference without formatting the expression first.
`Parser::tree_expr` uses the C++ parser's semantic actions for conversions,
overload resolution, temporaries and destructors. It caches parsed type
spellings, numeric tokens and template arguments for the program.

Statements and declarations stay in C++ text. A `TextOnly` parent can still
contain direct expressions. Bodies containing nested or anonymous routines
use text because the parser can read them more than once.

For a new operation, implement text output in `Writer::emit` and either add
the corresponding semantic action in `tree.cpp` or mark the node `TextOnly`.
`FTLC_PASCAL_TEXT=1` disables direct expressions for comparison.
`pascal.program_in_pieces` checks the result of a generated program and
compares direct, text and serial builds.

## Initial measurements

The initial measurements compared the typed tree with the previous frontend
that generated text during binding. Build times are medians at `-O3` on
12-core arm64.

| | A before | A with trees | B before | B with trees |
| --- | --- | --- | --- | --- |
| Whole build | 1.37 s | 1.00 s | 0.68 s | 0.50 s |
| Peak memory | 1,502 MB | 1,352 MB | 833 MB | 734 MB |
| Separate build from scratch | 0.90 s | 0.84 s | 0.54 s | 0.50 s |

Most of the speedup came from overlapping the two frontends. Passing trees
directly saved about 5% of a whole build. Releasing Pascal storage before IR
optimization reduced peak memory during inlining.

Scheduling after binding reduced evaluation-order temporaries from 26,900
to 15,700 in A and from 9,800 to 6,000 in B. Of the temporaries in those
builds, 115 and 110 lasted for the entire routine.

## Possible next steps

- **What a routine can change.** Most of the remaining temporaries protect a
  read from a call that might change it. A summary of each routine would remove
  many, starting with those that call nothing and only use their parameters.
  Like any fact about another body, it would have to be part of the cache key.
- **Statement expressions as trees.** Operands saved to a temporary
  (`({auto p1=...;})`) are the most common expressions that are still text.
- **Exact C++ types on every node.** Checked builds could compare them with
  Triac's, as they do for the facts, and more casts could be left out.
- **References recorded while binding.** Each object of a separate build of A
  receives about 775 structs, and its bodies name 75 to 180 of them. Keep this
  apart from what can make an object outdated. That also includes names that
  were looked up and not found, and new overloads.
- **Smaller Pascal tokens,** 16 bytes instead of 40. A has 1.8M of them.
- **String destructors out of line on exception paths.** Doing it everywhere
  saved 104 MB in A but made it run about 1% slower.
- **Captured variables by value** when neither side changes them afterwards.
  One of A's hottest routines captures seven by reference. Not measured.
- **Binding routines in parallel.** Needs numbering of names that doesn't
  depend on order, and a plan for specializations found by two workers. They
  already agree on names because constant arguments are keyed by value.
