// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "front/ast.h"
#include "ir/ir.h"

namespace Ftl::IR {

inline void (*undefined_vars_hook)() = nullptr;
struct UndefinedUse {
    Func* fn;
    Func* user;
    Function* irf;
};

struct LowerOptions {
    bool lifetime_marks = false;
    bool strict_aliasing = false;
    bool builtin = false;
    bool debug = false;
    bool debug_vars = false;
    bool call_scan = false;
    bool nonnull = false;
    bool link = false;
    Span<const Pair<u32, u32>> unit_checks; // First source line and enabled checks per unit.
    const Vec<String>* units = nullptr;
    UnorderedSet<const Func*>* reached = nullptr;
    Vec<UndefinedUse>* undefined = nullptr;
};

[[noreturn]] void report_undefined(Program& prog, const Vec<UndefinedUse>& undefined, const Vec<String>* units);

[[nodiscard]] int sysv_words(Type* t, char* w);

[[nodiscard]] Module lower(Program& prog, const LowerOptions& opts);

}
