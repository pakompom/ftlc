// MIT License, see LICENSE
#pragma once

#include "pascal/pascal.h"
#include "support/diag.h"

namespace Ftl::Pascal {

struct Mode {
    bool pc24 : 1 = false, compact : 1 = false, delphi_order : 1 = false, integer32 : 1 = false;
    bool bool_complete : 1 = false, range_check : 1 = false, overflow_check : 1 = false;
    bool pointer_math : 1 = false, auto_deref : 1 = true, long_strings : 1 = true, typed_address : 1 = false;
    bool delphi : 1 = true, writable_const : 1 = true;
    bool io_check : 1 = true, extended_syntax : 1 = true, assertions : 1 = false, scoped_enums : 1 = false;
    bool statement_expressions : 1 = true, type_inquiry : 1 = false, record_composition : 1 = false;
    bool type_helpers : 1 = false, implicit_generics : 1 = true;
    bool anonymous : 1 = true, references : 1 = true, nested_procvars : 1 = false, array_operators : 1 = true;
    bool inlining : 1 = true, stack_frames : 1 = false;
    u8 alignment = 8, enum_size = 1, pack_set = 1;

    u64 key() const {
        u64 bits = 0;
        for (bool b : {pc24, compact, delphi_order, integer32, bool_complete, range_check, overflow_check, pointer_math,
                       auto_deref, long_strings, typed_address, delphi, writable_const, io_check, extended_syntax,
                       assertions, scoped_enums, statement_expressions, type_inquiry, record_composition, type_helpers,
                       implicit_generics, anonymous, references, nested_procvars, array_operators,
                       inlining, stack_frames}) bits = bits * 2 + b;
        return ((bits << 16) + (alignment << 8) + (enum_size << 4) + pack_set) * 0x9e3779b97f4a7c15;
    }
};

// Fold an identifier only once per spelling. Literals keep counted bytes,
// including embedded NULs, and never alias a case-insensitive identifier.
struct Lexeme {
    String text, spelling;
    u64 hash = 0; // of the spelling, stable between runs
    const Lexeme* folded = this; // one entry for all spellings of an identifier
    mutable u32 mentioned = 0; // last query that found it, see Groups::visible
    Lexeme() = default;
    Lexeme(String text, String spelling);
};
inline const Lexeme end_word{};

enum class TK : u8 { End, Id, Integer, Real, Text, Symbol, Assert };
struct Token {
    const Lexeme* word = &end_word;
    const String* file = nullptr;
    u32 line = 0, column = 0;
    Mode mode;
    TK kind = TK::End;
    bool escaped = false;

    const String& text() const { return word->text; }
    const String& spelling() const { return word->spelling; }
};

struct Error {};
[[noreturn]] void error(const Token& at, const String& message, const Token* related = nullptr,
                        const String& note = {}, const String& help = {});
// Suppresses errors and warnings about a body that another group reports.
struct Quiet {
    static inline unsigned depth = 0;
    Quiet() { ++depth; }
    ~Quiet() { --depth; }
};
void warn_at(Warn kind, const Token& at, const String& message);

struct Scanner {
    const Options& options;
    String find_unit(const String& name, const String& from, const String& explicit_path = {});
    Vec<Token> scan(const String& path);
    Vec<Token> scan_text(const String& path, const String& source, StringView dialect);
    Vec<Token> scan_assertion(const Token& at);
    const Lexeme* identifier(StringView name);
    const Lexeme* literal(StringView text);

    // Keys refer to the owned lexemes, which stay put across table growth.
    UnorderedMap<StringView, Unique<Lexeme>> names, literals;
    const Lexeme* single[256] = {};
    bool heap_status = false; // the program reads heap counters
    struct LayoutAssertion : Lexeme {
        Vec<Token> condition;
    };
    Vec<Unique<LayoutAssertion>> assertions;
    struct Resource {
        Token at;
        String type, name;
        u16 language;
        String data;
    };
    Vec<Resource> resources;
    // The same directories are searched for every import in a unit graph.
    StringMap<StringMap<String>> directories;
    StringMap<Vec<String>> unit_paths;
};

} // namespace Ftl::Pascal
