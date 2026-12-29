// MIT License, see LICENSE
#pragma once

#include "support/common.h"

namespace Ftl::Pascal {

struct Options {
    Vec<String> unit_dirs, include_dirs, defines, undefines;
    String mode = "delphi";
    bool verbose = false;
    bool import_accessors = false;
};

String fold(StringView s);

// Group zero owns global storage, type metadata, unit initialization
// order and the program entry point.
struct Translation {
    String header, imports, definitions;
    Vec<String> declarations;
    Vec<String> bodies;
    StringMap<String> literals; // definitions by name, copied into the groups that use them
    String source(usize group) const;
};

Translation translate(const String& path, const Options& options, bool separate);

} // namespace Ftl::Pascal
