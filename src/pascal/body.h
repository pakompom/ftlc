// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

namespace Ftl::Pascal::body {

// Bound once per routine. Values still have a C++ spelling, but flow and
// storage decisions use Pascal declarations, types and transfer targets.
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
    Vec<String> preparations; // owner captures emitted beside each bound reference
    Vec<Statement> parts;
    Unique<Assignment> store;
    Vec<StorageUse> uses;
    String temp; // identity shared by implicit expressions in this construct
    bool down = false, exhaustive = false;

    // Filled after binding while the statement tree is stationary.
    Statement* parent = nullptr;
    Statement* target = nullptr;
    u8 transfers = 0; // kinds of jump that must resume after this try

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
String lower(const Statement& root);

} // namespace Ftl::Pascal::body
