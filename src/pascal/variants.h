// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

// The type Variant. Its operations are calls of the library unit Variants.
namespace Ftl::Pascal::variant {

// The values of TVarType.
namespace holds { enum : int {
    Empty, Null, SmallInt, Integer, Single, Double, Currency, Date, OleStr, Boolean = 11, Variant = 12, ShortInt = 16, Byte = 17,
    Word = 18, LongWord = 19, Int64 = 20, QWord = 21, String = 256
}; }

// Conversions of assignments and casts. Empty without one for the type.
Optional<Expr> from_value(Parser& p, Expr e);
Optional<Expr> to_value(Parser& p, Expr e, Type* t);

Expr binary(Parser& p, At at, Expr left, Expr right);
Expr unary(Parser& p, At at, Expr e);
// One element of an array that a Variant holds. It can be assigned to if an
// assignment follows.
Expr element(Parser& p, Expr array, Vec<Expr> indices, At at);

} // namespace Ftl::Pascal::variant
