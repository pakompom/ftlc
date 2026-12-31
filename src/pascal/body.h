// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

namespace Ftl::Pascal::body {

// Flow and storage analysis use Pascal symbols and types for bound expressions.
enum class Op : u8 {
    Empty, List, Block, Call, Store, Update, If, While, Repeat, Counted, Elements,
    Enumerator, With, Case, Arm, Finally, Except, Handler, Raise, Reraise,
    Exit, Break, Continue, Goto, Label, Declare
};

struct Statement {
    Op op = Op::Empty;
    At at = nullptr;
    Symbol* symbol = nullptr; // handler variable, label or inline variable
    Type* match = nullptr; // typed exception handler
    Vec<Expr> args;
    Vec<Statement> parts;
    Unique<Assignment> store;
    Vec<StorageUse> uses;
    String temp; // shared temporary name for implicit expressions
    bool down = false, exhaustive = false;

    // Set after binding, once statement addresses are stable.
    Statement* parent = nullptr;
    Statement* target = nullptr;
    u8 transfers = 0; // bitmask of pending transfers through this try block

    Statement() = default;
    explicit Statement(Op kind, At origin = nullptr) : op(kind), at(origin) {}
    void assign(Assignment value) { store = std::make_unique<Assignment>(std::move(value)); }
    bool loop() const {
        return op == Op::Counted || op == Op::Elements || op == Op::Enumerator ||
               op == Op::While || op == Op::Repeat;
    }
    bool protected_block() const { return op == Op::Finally || op == Op::Except; }
};

inline u8 transfer_bit(Op op) {
    return op == Op::Exit ? 1 : op == Op::Break ? 2 : 4;
}

void analyze(Statement& root, Routine* proc);
bool accessor(const Statement& root, Routine* proc);
// Decide the temporaries of a bound and analyzed routine. From then on every
// expression is C++ whose evaluation order is explicit.
void schedule(Statement& root, Scheduler& order);
// Start at the given source position and leave it at the end of the text.
String write(const Statement& root, Routine* proc, Lines& lines, Trees* trees);

} // namespace Ftl::Pascal::body
