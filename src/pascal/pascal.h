// MIT License, see LICENSE
#pragma once

#include "support/common.h"

namespace Ftl::Pascal {

struct Options {
    Vec<String> unit_dirs, include_dirs, defines, undefines;
    String mode = "delphi";
    bool long_strings = true;
    bool strict_utf8 = false;
    bool check_nil = false;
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

struct Library {
    String name;
    bool framework = false;
    bool operator==(const Library&) const = default;
};

struct Compiler;
struct Groups;
struct Trees;

// Library selection runs before the first routine body is bound. Include the
// C and C++ names emitted by the binder even if the runtime doesn't use them.
inline constexpr StringView library_names[] = {
    "atan", "bit_cast", "cos", "current_exception", "exception_ptr", "exp", "log", "move", "rethrow_exception",
    "sin", "sqrt", "trunc", "exit", "fprintf", "getpid", "pthread_self", "stderr", "strcmp",
};

// Generated C++ with optional references to expression trees.
struct Piece {
    String text;
    Unique<Trees> trees;
};

// Scan units and bind declarations up front. Bind routine bodies during
// translation so separate builds can skip cached objects and compile
// groups in independent workers.
class Program {
public:
    Program(const String& path, const Options& options, bool separate);
    ~Program();
    const Vec<Library>& libraries() const;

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

    // Send declarations before their uses so the parser can start early.
    // Disable trees when exporting C++. Return false on error.
    using Sink = std::function<void(Piece)>;
    bool write(const Sink& sink, bool trees);

    // Return the group's cache key, or an empty string if a previous import changed.
    String key(usize group, const String& imports);

private:
    Options options_;
    Unique<Compiler> compiler_;
    Unique<Groups> groups_;
};

// With multiple jobs, bind Pascal routines while the caller parses C++.
class Stream {
    struct State;
    Unique<State> state;

public:
    Stream(const String& path, const Options& options, bool parallel);
    ~Stream();
    const Vec<Library>& libraries() const;
    // Text and trees stay valid until the stream is destroyed. At EOF,
    // print diagnostics and exit on error.
    bool next(StringView& text, Vec<const void*>& trees);
};

} // namespace Ftl::Pascal
