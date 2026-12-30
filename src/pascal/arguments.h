// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

namespace Ftl::Pascal::calls {

// Bound to the actual operands of one call after overload resolution. The
// operands live in the parser's argument vector until this plan is lowered.
// In particular a view and the value owning its storage are distinct.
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
               (form == Slice && !operand.items[1].constant);
    }
    Demand bound_demand() const;
    String bound_value() const;

    // When storage is supplied, bind this argument now and retain its
    // dependencies until the call. Otherwise emit a single full expression.
    String lower(Parser& p, String* storage = nullptr, const String& length = {}) const;
};

// Whether a variable parameter of the same call can replace the text of a
// const one, which then needs a reference of its own.
bool overwritten(const Vec<Actual>& args, usize index);

struct Step {
    enum Part : u8 { Operand, Bound, Receiver, Target };
    Part part;
    usize index = 0;
};

Vec<Step> schedule(const Vec<Actual>& args, const Vec<Argument>& demands, const Expr& callee,
                   unsigned reserved, bool receiver, bool indirect, bool delphi, bool cdecl);

} // namespace Ftl::Pascal::calls
