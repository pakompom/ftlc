// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

namespace Ftl::Pascal::calls {

// Actual borrows its operand from the parser's argument vector until lowering.
struct Actual {
    enum Form : u8 {
        Value, Variable, Reinterpret, Address, Temporary, TextData,
        Element, Elements, Array, Dynamic, Slice
    };
    Expr& operand;
    Type* formal;
    Pass pass;
    Form form;

    bool writable() const { return pass == Pass::Var || pass == Pass::Out; }
    bool managed_out() const {
        return pass == Pass::Out && (formal->kind == Kind::Untyped ? operand.type : formal)->managed;
    }
    bool open() const { return formal->kind == Kind::Open; }
    bool array_result() const {
        return (form == Array || form == Dynamic) && operand.invoked && !operand.lvalue;
    }
    bool split_bound() const {
        return (form == Dynamic && operand.lvalue && !operand.effect) ||
               (form == Slice && !operand.rest->items[1].constant);
    }
    Demand bound_demand() const;
    String bound_value() const;

    // Supply storage to retain temporaries until the call.
    String lower(Parser& p, String* storage = nullptr, const String& length = {}) const;
};

// Retain a const string or dynamic array if a var argument may alias it.
bool overwritten(const Vec<Actual>& args, usize index);

struct Step {
    enum Part : u8 { Operand, Bound, Receiver, Target };
    Part part;
    usize index = 0;
};

Vec<Step> schedule(const Vec<Actual>& args, const Vec<Argument>& demands, const Expr& callee,
                   unsigned reserved, bool receiver, bool indirect, bool delphi, bool cdecl);

} // namespace Ftl::Pascal::calls
