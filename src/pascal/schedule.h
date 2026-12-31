// MIT License, see LICENSE
#pragma once

#include "pascal/code.h"

namespace Ftl::Pascal {

// Turns evaluation order into C++. An operand gets a temporary only if
// evaluating it later could change the result. The result has none of the
// operations that describe order, so lowering it again changes nothing.
class Scheduler {
    int& names;  // number of the last temporary
    bool lambda; // outside a routine, where C++ has no statement expressions
    // What the slots of the enclosing orders stand for.
    Vec<Pair<Code, Code>> operands;

public:
    Scheduler(int& last, bool global) : names(last), lambda(global) {}
    Code lower(Code x) { return lower(x, false); }

private:
    struct Part { Code slot, name; bool save; };

    Code lower(Code x, bool write);
    Code order(Code x, bool write);
    Code join(Code x, Code place);
    Code rebuild(Code x);
    Code bind(Steps& steps, Node::Binding how, StringView prefix, Code value);
    Code save(Steps& steps, Code slot, Code value);
    Code unnamed(Code slot, Code value) const;
};

} // namespace Ftl::Pascal
