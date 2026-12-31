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
struct Trees;

// Part of a whole program. The text can refer to expressions as trees.
struct Piece {
    String text;
    Shared<const Trees> trees;
};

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

    // Write a whole program in pieces of C++. Each uses only what an earlier
    // piece declares, so compiling can start while later bodies are bound.
    // Returns false after an error. Only this compiler can read trees.
    using Sink = std::function<void(Piece)>;
    bool write(const Sink& sink, bool trees);

    // Return the group's cache key, or an empty string if a previous import changed.
    String key(usize group, const String& imports);

private:
    Options options_;
    Unique<Compiler> compiler_;
    Unique<Groups> groups_;
};

// Binds routine bodies on another thread while the caller compiles the
// pieces written so far. Trees stay valid until the stream is destroyed.
class Stream {
    struct State;
    Unique<State> state; // shared with the thread until next() returns false

public:
    Stream(const String& path, const Options& options, bool parallel);
    ~Stream();
    // Wait for the next piece, which stays valid like its trees. At the end,
    // print the program's diagnostics. Exits if there was an error.
    bool next(StringView& text, Vec<const void*>& trees);
};

} // namespace Ftl::Pascal
