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

String fold(StringView s);

struct Compiler;
struct Groups;

// A bound Pascal program. Constructing one scans every unit and binds all
// declarations. Routine bodies wait until their group is translated, so a
// separate build only binds the bodies of the objects it has to rebuild.
// Groups are independent. A forked worker can translate one by itself.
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
        // What the group took from the bodies of other groups. Only known
        // once it has been translated. Pass it to key() in a later build.
        String imports;
    };
    Group translate(usize group);

    // Identifies everything a translation reads. Empty if an import from an
    // earlier translation has changed since.
    String key(usize group, const String& imports);

private:
    Options options_;
    Unique<Compiler> compiler_;
    Unique<Groups> groups_;
};

} // namespace Ftl::Pascal
