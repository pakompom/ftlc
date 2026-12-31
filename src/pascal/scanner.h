// MIT License, see LICENSE
#pragma once

#include "pascal/pascal.h"
#include "support/diag.h"

#include <atomic>
#include <ctime>
#include <mutex>

namespace Ftl::Pascal {

struct Mode {
    bool pc24 : 1 = false, compact : 1 = false, delphi_order : 1 = false, integer32 : 1 = false;
    bool bool_complete : 1 = false, range_check : 1 = false, overflow_check : 1 = false;
    bool pointer_math : 1 = false, auto_deref : 1 = true, long_strings : 1 = true, typed_address : 1 = false;
    bool delphi : 1 = true, writable_const : 1 = true, implicit_result : 1 = true;
    bool io_check : 1 = true, extended_syntax : 1 = true, assertions : 1 = false, scoped_enums : 1 = false;
    bool statement_expressions : 1 = true, type_inquiry : 1 = false, record_composition : 1 = false;
    bool type_helpers : 1 = false, implicit_generics : 1 = true;
    bool anonymous : 1 = true, references : 1 = true, nested_procvars : 1 = false, array_operators : 1 = true;
    bool inlining : 1 = true, stack_frames : 1 = false;
    bool c_operators : 1 = true; // C-style assignment operators (+=, etc.)
    bool excess_precision : 1 = false; // real operations always use Double
    bool published : 1 = false; // $M+, default class visibility is published
    bool raw_interfaces : 1 = false; // $INTERFACES CORBA
    bool pointer_to_procvar : 1 = true, duplicate_locals : 1 = true, repeat_forward : 1 = false;
    bool nested_comments : 1 = false, classic_procvars : 1 = true, objective_c : 1 = false, var_string_checks : 1 = true;
    bool unicode_strings : 1 = false;
    bool inherit_rtti : 1 = true, prefixed_attributes : 1 = true;
    u8 pack_set : 4 = 1;
    u8 alignment : 5 = 8, enum_size : 3 = 1;
    u8 rtti = 0; // field visibility in the low nibble, properties in the high nibble

    u64 key() const {
        u64 bits = 0;
        for (bool b : {objective_c, pc24, compact, delphi_order, integer32, bool_complete, range_check, overflow_check, pointer_math,
                       auto_deref, long_strings, unicode_strings, typed_address, delphi, writable_const, io_check, extended_syntax,
                       assertions, scoped_enums, statement_expressions, type_inquiry, record_composition, type_helpers,
                       implicit_generics, anonymous, references, nested_procvars, array_operators,
                       inlining, stack_frames, published, c_operators, excess_precision, raw_interfaces,
                       pointer_to_procvar, duplicate_locals, repeat_forward, nested_comments, implicit_result, classic_procvars,
                       var_string_checks, inherit_rtti, prefixed_attributes})
            bits = bits * 2 + b;
        return ((bits << 20) + (rtti << 12) + (alignment << 7) + (enum_size << 4) + pack_set) * 0x9e3779b97f4a7c15;
    }
};

// Fold an identifier only once per spelling. Literals keep counted bytes,
// including embedded NULs, and never alias a case-insensitive identifier.
struct Lexeme {
    String text, spelling;
    u64 hash = 0; // stable hash of the original spelling
    const Lexeme* folded = this; // one entry for all spellings of an identifier
    mutable u32 mentioned = 0; // last query that found it, see Groups::visible
    static constexpr int record = 2;
    mutable bool generic_routine = false; // at least one declaration with this folded name
    i8 nesting = 0; // 1 opens a block of statements, -1 closes one
    const Lexeme* next = nullptr;
    StringView bytes() const { return spelling.empty() ? text : spelling; }
};
inline const Lexeme end_word{};

// Shared lexeme pool for parallel unit scans.
class Words {
    static constexpr usize size = 1 << 16;
    using Table = std::unique_ptr<std::atomic<const Lexeme*>[]>;
    Table names{new std::atomic<const Lexeme*>[size]()}, literals{new std::atomic<const Lexeme*>[size]()};
    const Lexeme* single[256];
    static const Lexeme* find(const Lexeme* first, const Lexeme* last, u64 hash, StringView text);

public:
    Words();
    ~Words();
    static u64 hash(StringView text);
    const Lexeme* identifier(StringView name);
    const Lexeme* literal(StringView text);
    bool has_identifier(StringView name) const;
};

enum class TK : u8 { End, Id, Integer, Real, Text, Symbol, Directive, RoutineName };
struct Token {
    const Lexeme* word = &end_word;
    const String* file = nullptr;
    u32 line = 0, column : 24 = 0;
    TK kind : 4 = TK::End;
    bool escaped : 1 = false, wide_text : 1 = false;
    Mode mode;

    const String& text() const { return word->text; }
    const String& spelling() const { return word->spelling; }
};

static_assert(sizeof(Token) <= 32);

struct Error {};
[[noreturn]] void error(const Token& at, const String& message, const Token* related = nullptr,
                        const String& note = {}, const String& help = {});
// Suppress diagnostics during speculative work. Errors still throw,
// and warnings can abort the scan.
struct Quiet {
    static inline thread_local unsigned depth = 0;
    static inline thread_local bool discard = false;
    bool outer = discard;
    explicit Quiet(bool stop = false) { ++depth, discard |= stop; }
    ~Quiet() { --depth, discard = outer; }
    Quiet(const Quiet&) = delete;
};
void warn_at(Warn kind, const Token& at, const String& message);
bool warns(Warn kind);
bool failed(); // whether this thread has reported an error

// Diagnostics share state with the C++ frontend. While both run, a binding
// thread holds its reports until the main thread can print them.
struct HeldReports {
    static thread_local HeldReports* active;
    Vec<Function<void()>> reports;
    bool failed = false;
    Array<bool, usize(Warn::Count)> enabled{};
    HeldReports();
    void print();
};

// Conditional symbols with optional integer values.
using Defines = StringMap<Optional<int>>;

struct Resource {
    Token at;
    String type, name;
    u16 language;
    String data;
};

// Keep all branches of declaration-dependent directives such as $IF SizeOf(T) = 8.
// Defer directive effects and dependent symbol lookups until parsing.
struct Conditional : Lexeme {
    enum Part : u8 { If, ElseIf, Else, End, Define, Undefine, Resources, LinkLib, LinkFramework, Warning, Failure };
    Part part = End;
    Vec<Token> condition; // ends with an End token
    Optional<int> value; // optional integer in $DEFINE
    Vec<Resource> resources;
};
struct ConditionOperands {
    virtual bool declared(const String& name) = 0;
    virtual i64 value(Vec<Token> expression) = 0;
};
// Return nullopt if evaluation needs declarations and operands is null.
Optional<bool> evaluate(const Token& at, const Vec<Token>& condition, const Defines& symbols, ConditionOperands* operands);

struct Scanned {
    Vec<Token> tokens;
    Vec<Resource> resources;
    Vec<Library> libraries;
    Vec<Unique<Conditional>> conditionals;
    Defines symbols; // initial values of symbols modified by deferred directives
    Vec<String> unit_dirs;
};

// Each unit can be scanned on a separate thread.
struct Scanner {
    const Options& options;
    Words words;
    const std::time_t build_time = std::time(nullptr);
    // Cache directory listings across unit lookups.
    StringMap<StringMap<String>> directories;
    std::mutex directory_lock;

    explicit Scanner(const Options& o) : options(o) {}
    String find_unit(const String& name, const String& from, const Vec<String>& unit_dirs, const String& explicit_path = {});
    Scanned scan(const String& path);
    Scanned scan_text(const String& path, const String& source, StringView dialect, bool long_strings = true);
};

} // namespace Ftl::Pascal
