// MIT License, see LICENSE
#pragma once

#include "support/common.h"

namespace Ftl::Pascal {

struct Options {
    Vec<String> unit_dirs, include_dirs, defines, undefines;
    String mode = "delphi";
    bool verbose = false;
    bool import_accessors = false;
    bool source_lines = false; // line numbers are part of the output, e.g. with -g
};

inline String fold(StringView s) {
    String result(s);
    for (char& c : result)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return result;
}

struct Compiler;
struct Groups;

// Scan units and bind declarations up front. Bind routine bodies during
// translation so separate builds can skip cached objects and compile
// groups in independent workers.
class Program {
public:
    Program(const String& path, const Options& options, bool separate);
    ~Program();

    // Group zero owns global storage, type metadata, the built-in library,
    // unit initialization order and the program entry point.
    usize groups() const;
    usize weight(usize group) const; // rough amount of source text

    struct Group {
        String source;
        // Body dependencies discovered during translation. Pass to key() on the next build.
        String imports;
    };
    Group translate(usize group);

    // Return the group's cache key, or an empty string if a previous import changed.
    String key(usize group, const String& imports);

private:
    Options options_;
    Unique<Compiler> compiler_;
    Unique<Groups> groups_;
};

} // namespace Ftl::Pascal
