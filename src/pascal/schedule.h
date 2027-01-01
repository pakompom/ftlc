// MIT License, see LICENSE
#pragma once

#include "pascal/code.h"

namespace Ftl::Pascal {

// Resolve evaluation order and access to storage before writing a routine.
class Scheduler {
    int& names;  // number of the last temporary
    bool lambda; // outside a routine, where C++ has no statement expressions
    struct Operand { Code slot, value; };
    SmallVec<Operand, 8> operands;

public:
    Scheduler(int& last, bool global) : names(last), lambda(global) {}
    Code lower(Code x) { return lower(x, false); }

private:
    Code lower(Code x, bool write);
    Code location(Code x);
    Code order(Code x, bool write, bool address = false);
    Code join(Code x, Code place);
    Code bind(Steps& steps, Node::Binding how, StringView prefix, Code value);
    Code save(Steps& steps, Code slot, Code value);
    Code unnamed(Code slot, Code value) const;
};

} // namespace Ftl::Pascal
