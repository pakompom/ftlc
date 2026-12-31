# The Pascal expression tree

How the Pascal frontend turns a routine into something FTLC can compile, why
it works that way, and what could follow. Numbers come from two large programs,
A (324 units, 10,490 routines) and B (224 units, 6,370 routines).

## Overview

```
scan, declarations   whole program, before anything is written
      │
   binder            names, types, overloads, conversions, constants
      │              states evaluation order without choosing temporaries
   scheduler         decides temporaries and owners once a routine is complete
      │
   writer            C++ text, and trees for expressions FTLC can build itself
      │
   pieces            about 128 KB of routines at a time, while FTLC compiles
                     the earlier ones
```

There is no IR of our own. FTLC has one, with a good optimizer. What was
missing is a place where the program is still Pascal and already fully
resolved. C++ remains the complete output: `--emit-cpp` uses the same writer,
and other compilers accept the result.

| File | Contents |
| --- | --- |
| `code.h`, `code.cpp` | nodes, their builders and the writer |
| `schedule.h`, `schedule.cpp` | evaluation order and temporaries |
| `lower.cpp` | schedules, then writes the statements of a routine |
| `tree.cpp` | builds FTLC expressions from trees |
| `groups.cpp` | splits a program into pieces or separate objects |
| `units.cpp` | runs the binder beside FTLC |

## Nodes

- A node is 32 bytes plus its operands and never changes, so expressions share
  nodes instead of copying text. Conversions and runtime calls are explicit.
- A `Place` holds the read and the write form of a location, such as `[]` and
  `.write()` on a string. The user of a location says which one it needs.
- An operand is shared only through the two forms of a `Place` or through a
  `Slot`. Anything that visits expressions must follow one form and enter a
  slot once, or nested expressions take exponential time.
- Only the writer adds parentheses, from the precedence of each node.
- Nodes are released after each routine, in reverse order, because binding a
  routine can bind another one first. A constant that outlives its routine is a
  `Stored` expression, which copies its nodes to permanent storage. Any new
  place that keeps an expression must use it. It rejects constants that would
  need a temporary.
- `Splice` holds C++ without a node of its own: lambdas, a few operators and
  record initializers. A closure is one text because it contains whole routines.
- The Pascal type of an expression isn't always its C++ type. PC24 helpers
  return `float` for an `Extended`. Only conversions and numbers record their
  exact C++ type, and a cast is left out only next to one of those.

### Facts

The scheduler needs to know what evaluating an expression means. Each node
states that as `Fact` bits, and builders derive them from the operands. The
binder never copies them from one expression to another, so a new kind of
expression can't lose them.

| Fact | Meaning | Stated by |
| --- | --- | --- |
| `Acts` | another operand could notice it | every call and method, unless `code.cpp` lists it as harmless; `cpp::acting` for anything else |
| `Raises` | can raise, but changes nothing | calls that `code.cpp` lists, such as range checks and `as` |
| `Stored` | names storage that something else can change or release | variables, dereferences and helpers that return a reference (`cpp::stored`) |
| `Split` | reading and writing need different code | `Place` |
| `Kept` | needs a slot of its routine, so it can't be a constant | `Parser::keep` |

A call acts by default, so forgetting to classify a new helper costs at most a
temporary. The other way round, a forgotten helper meant a wrong order or a
read of freed memory. Being exact about the lists also removed about 6% of the
temporaries.

One property belongs to variables instead. A local is *confined* until
`cpp::expose` says that a reference to it can outlive an expression: `@`, a
parameter passed by reference (including `const` records), a method or method
pointer of a record, `with`, `for in`, or capture by a nested routine.

Builds with `FTL_CHECKED` verify these claims. No routine may receive a
reference to a confined variable, and a helper that returns a C++ reference has
to be `Stored`. Run the Pascal tests with such a build after adding helpers or
ways to pass arguments. To check lifetimes, build the output of `--emit-cpp`
with Clang's `-fsanitize=address`: a dangling reference often still prints the
right result.

## Lifetimes

A temporary has one of two lifetimes.

- **Its expression.** This is the default and what C++ does by itself.
- **Its routine.** `Parser::keep` moves it to a slot declared at the start of
  the routine, one per place in the source. A loop replaces the previous value.

A temporary is kept if something can point into it, such as the string behind
`PAnsiChar(A + B)`, an element of a returned array or a pointer field of a
returned record. If a call can return an address (`Type::points`), as its
result or through a `var` or `out` parameter, that includes its temporary
receiver and arguments. It is also kept if releasing it can run user code:
interfaces, variants and records with a finalizer. So such a pointer stays
valid until the routine returns or a loop replaces the value, and no finalizer
runs between computing a value and storing it. An address that a callee saves
elsewhere isn't covered. The reference compiler keeps all managed temporaries
this long. We do it only where it can matter, and don't copy the exact number
or order of finalizer calls.

An element or base part of a temporary is a value, not a location. Otherwise it
could be bound by reference and outlive the temporary.

C++ destroys value parameters at the end of the whole statement. A call that
passes such a value therefore saves its result first.

## Evaluation order

The binder lists the operands of an operation as the slots of an `Order`, in
the order Pascal evaluates them. When the routine is complete, `body::schedule`
rewrites all of its expressions. Afterwards no node describes order anymore,
and the writer makes no decisions. What a slot stands for is known only to the
scheduler, while it is inside that order.

An operand is written in place if evaluating it there can't change the result,
and saved to a temporary otherwise. Two operands interfere if

- both act or raise, or
- one acts and the other reads something it could change. A read of confined
  variables is safe unless the acting operand uses them.

Joins are flattened once, at the end. In them only operands that are `Stored`
need saving, because the runtime keeps a pointer to each operand's characters.
When a variable is extended (`S := S + X`), an `Append` names it separately, so
no comparison of scheduled code is needed.

Delphi order depends on register pressure and on whether an inline call's
result is saved early. `Demand` and `PreparedCall` in the binder still answer
that, because the answer selects between two orders before there is a tree. An
inline routine counts only if its body comes before the call, in the same unit
or in one that this unit uses (`Compiler::follows`). That depends on the source
alone, so whole, separate and incremental builds agree. The cache keys contain
these positions, because moving a body changes its callers.

Compared with deciding while binding, this cut the temporaries for evaluation
order from 26,900 to 15,700 in A and from 9,800 to 6,000 in B. 115 and 110
temporaries are kept for the whole routine.

## Simplification

Only what needs Pascal knowledge belongs here. At present that is one rule: a
join of ASCII literals and integers that becomes a wide string is written as
UTF-16 at once instead of being converted. A had 1,813 such conversions and
now has 2.

**Tested and rejected:** calling a method directly when only one class
implements it. It covers 60% of A's virtual calls but gained about 0.5% at run
time, and it crashed B, which casts an object to an unrelated class with a
compatible slot. A correct version needs a guard, for even less gain.

## Pieces

A piece contains only what later C++ may rely on: new types, prototypes,
literals and type information come before the bodies that use them. Class
tables, class tests and `main` come last, when classes have their final
numbers. The parser asks for the next piece when it reaches the end of the
current one, so the frontends overlap without sharing mutable state.

- A type, symbol or routine named by a piece must not change afterwards.
- FTLC selects library declarations by scanning the first piece for names, so
  that piece lists the ones that bodies can use in a disabled block.
- Pascal's diagnostics are held on its thread and printed at the end, in order.
  Use `warns()` and `failed()` there instead of the global state.
- With `-j1` the binder finishes first. The output is the same.
- An error in the generated C++ stops the binder before the process exits.
- Pascal's memory is freed after parsing and reused by the optimizer.

## Trees instead of text

In a whole build, the writer replaces each expression that FTLC can build
itself by a mark, `\x01` and a number. The mark is one token, and
`Parser::tree_expr` builds the expression with the same `finish_*` functions
the parser uses. So conversions, temporaries, destructors and overloads work
as they do for C++, and only lexing and syntax are skipped. That covers 40%
of A's tokens.

A runtime function is known by its name, which `cpp::callee` classifies once.
`tree.cpp` parses the spelling of types, numbers and template instances the
first time it meets them, and of any other name each time.

Statements and declarations stay text. So does any expression with an
operation `tree.cpp` doesn't know, while its operands can still be trees. This
needs no fallback per routine. Routines with nested or anonymous routines stay
text because FTLC may read their bodies more than once.

`FTLC_PASCAL_TEXT=1` turns trees off. **Both ways must build the same binary,**
except for columns in sanitizer messages. If they don't, `tree.cpp` or the
writer has a bug. `pascal.program_in_pieces` checks this on a generated
program. Adding an operation takes a case in `Writer::emit`, which decides
whether it can be a tree, and one in `tree.cpp`.

## Results

Median of whole builds at `-O3` on a 12-core arm64 machine, against the
version that generated text while binding:

| | A before | A now | B before | B now |
| --- | --- | --- | --- | --- |
| Whole build | 1.37 s | 1.00 s | 0.68 s | 0.50 s |
| Peak memory | 1,502 MB | 1,352 MB | 833 MB | 734 MB |
| Separate build from scratch | 0.90 s | 0.84 s | 0.54 s | 0.50 s |

Most of the time comes from the overlap. Trees save about 5% of a whole build,
and freeing Pascal's memory early accounts for the drop in the peak. The peak
itself is reached while the optimizer inlines.

## Possible next steps

None of these is needed for the design to work.

- **What a routine can change.** Most of the remaining temporaries protect a
  read from a call that might change it. A summary of each routine would remove
  many, starting with those that call nothing and only use their parameters.
  Like any fact about another body, it would have to be part of the cache key.
- **Statement expressions as trees.** Operands saved to a temporary
  (`({auto p1=...;})`) are the most common expressions that are still text.
- **Exact C++ types on every node.** Checked builds could compare them with
  FTLC's, as they do for the facts, and more casts could be left out.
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
  already have the same name everywhere, because the key of a constant argument
  is its value and not its spelling.

A fact taken from another routine's body is a dependency. In a separate build
it has to be part of the cache key.

## Known difference

The reference compiler evaluates the right operand first when a join has
exactly two operands and both are calls. Longer joins go left to right. We
always go left to right.
