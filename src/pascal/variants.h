// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

namespace Ftl::Pascal::variant {

// TVarType tags used by the runtime.
namespace holds { enum : int {
    Empty, Null, SmallInt, Integer, Single, Double, Currency, Date, OleStr, Boolean = 11, Variant = 12, ShortInt = 16, Byte = 17,
    Word = 18, LongWord = 19, Int64 = 20, QWord = 21, String = 256
}; }

// An empty result indicates an unsupported conversion.
Optional<Expr> from_value(Parser& p, Expr e);
Optional<Expr> to_value(Parser& p, Expr e, Type* t);

Expr binary(Parser& p, At at, Expr left, Expr right);
Expr unary(Parser& p, At at, Expr e);
Expr element(Parser& p, Expr array, Vec<Expr> indices, At at);

} // namespace Ftl::Pascal::variant
