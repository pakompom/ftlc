// MIT License, see LICENSE
#include "pascal/scanner.h"
#include "front/lexer.h"
#include "support/diag.h"
#include "support/track.h"

#include <dirent.h>
#include <sys/stat.h>

namespace Ftl::Pascal {

static SrcLoc source_location(const Token& at) {
    // Register original source lines lazily. Successful builds shouldn't
    // pay to keep a second copy of every unit for diagnostic formatting.
    static thread_local StringMap<u32> starts;
    if (at.file && at.line) {
        auto& start = starts[*at.file];
        if (!start) {
            Vec<String> lines;
            String text;
            if (!at.file->starts_with('<') && read_regular_file(*at.file, text)) {
                usize from = text.starts_with("\xef\xbb\xbf") ? 3 : 0;
                while (from <= text.size()) {
                    usize end = text.find('\n', from);
                    lines.push_back(text.substr(from, end - from));
                    if (end == String::npos) break;
                    from = end + 1;
                }
            }
            if (lines.size() < at.line) lines.resize(at.line);
            start = diag_foreign_file(*at.file, lines);
        }
        return {start + at.line - 1, at.column};
    }
    return {};
}

[[noreturn]] void error(const Token& at, const String& message, const Token* related,
                        const String& note, const String& help) {
    Diagnostic d;
    d.message = message;
    d.loc = source_location(at);
    if (at.kind == TK::Id || at.kind == TK::Symbol) {
        d.has_span = true;
        d.span_at = d.loc;
        d.span_len = u32(at.text().size()) + at.escaped;
    }
    if (related && related->file && !related->file->starts_with('<'))
        d.notes.emplace_back(DiagNote::Plain, source_location(*related), note, String(),
                             u32(related->text().size()));
    d.help = help;
    diag_report(std::move(d));
    throw Error{};
}

void warn_at(Warn kind, const Token& at, const String& message) {
    if (!warn_on(kind) || !at.file || at.file->starts_with('<')) return;
    auto loc = source_location(at);
    diag_span(loc, u32(at.text().size()) + at.escaped);
    warning(kind, loc, "{}", message);
}

String fold(StringView s) {
    String result(s);
    for (char& c : result)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return result;
}

const Lexeme* Scanner::identifier(StringView name) {
    auto it = names.find(name);
    if (it != names.end()) return it->second.get();
    auto* word = new Lexeme{fold(name), String(name)};
    names.emplace(StringView(word->spelling), Unique<Lexeme>(word));
    return word;
}

const Lexeme* Scanner::literal(StringView text) {
    // Punctuation and single decimal digits make up most literal tokens.
    if (text.size() == 1 && single[u8(text[0])]) return single[u8(text[0])];
    auto it = literals.find(text);
    if (it != literals.end()) return it->second.get();
    auto* word = new Lexeme{String(text), {}};
    literals.emplace(StringView(word->text), Unique<Lexeme>(word));
    if (text.size() == 1) single[u8(text[0])] = word;
    return word;
}

namespace scan_impl {

static String directory(const String& file) {
    usize end = file.rfind('/');
    if (end == String::npos) return ".";
    return file.substr(0, end ? end : 1);
}

static String join(const String& dir, const String& name) {
    if (dir.empty() || dir == "." || name.starts_with('/')) return name;
    return dir + (dir.ends_with('/') ? "" : "/") + name;
}

static bool regular(const String& name) {
    struct stat info{};
    return !stat(name.c_str(), &info) && S_ISREG(info.st_mode);
}

static const String* source_file(const String& path, String& storage) {
    if (auto* r = Track::recorder) {
        auto it = r->headers.find(path);
        if (it != r->headers.end()) {
            Track::add(Track::Read, path, String(it->second.stamp));
            return &it->second.bytes;
        }
    }
    if (!read_regular_file(path, storage)) return nullptr;
    Track::read(path, storage);
    return &storage;
}

// Keep the original filename for diagnostics even when uses clauses on
// case-sensitive filesystems differ from the actual spelling.
static String lookup(Scanner& scan, const String& dir, String name) {
    for (char& c : name)
        if (c == '\\') c = '/';
    String exact = join(dir, name);
    if (regular(exact)) return exact;
    if (name.find('/') != String::npos) Track::probe(exact);
    String path = name.starts_with('/') ? "/" : dir;
    for (usize start = 0; start < name.size();) {
        usize end = name.find('/', start);
        String piece = name.substr(start, end - start);
        if (piece == "..") path = join(path, piece);
        else if (!piece.empty() && piece != ".") {
            String key = fold(piece);
            String entry = Track::folded_name(scan.directories, path, key);
            if (Track::on()) Track::add(Track::Folded, path + "/" + key, entry);
            if (entry.empty()) return {};
            path = join(path, entry);
        }
        if (end == String::npos) break;
        start = end + 1;
    }
    // An exact spelling has priority over another case variant.
    if (path != exact) Track::probe(exact);
    if (regular(path)) return path;
    Track::probe(path);
    return {};
}

static String cpu() {
    if (arch_info.arch == Arch::X64) return "x86_64";
    if (arch_info.arch == Arch::A64) return "aarch64";
    return String(arch_info.name);
}

static String os() {
    if (target_os_macos) return "darwin";
    if (target_os_windows) return "win64";
    return String(os_info.name);
}

static bool letter(char c) {
    return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || u8(c) >= 128;
}

static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool number_start(char c) { return digit(c) || c == '$' || c == '&' || c == '%'; }
static bool space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

static StringView trim(StringView s) {
    while (!s.empty() && space(s.front())) s.remove_prefix(1);
    while (!s.empty() && space(s.back())) s.remove_suffix(1);
    return s;
}

static bool flag(const Token& at, StringView value) {
    if (value == "+" || value == "on") return true;
    if (value == "-" || value == "off") return false;
    error(at, "expected +, -, ON or OFF in compiler directive");
}

static void check_symbol(const Token& at, const String& name) {
    if (name.empty() || !letter(name.front())) error(at, "expected conditional symbol");
    for (char c : name)
        if (!letter(c) && !digit(c)) error(at, "invalid conditional symbol '" + name + "'");
}

static String path_argument(const Token& at, StringView value) {
    if (value.empty() || (value.front() != '\'' && value.front() != '"')) return String(value);
    char quote = value.front();
    String result;
    for (usize i = 1; i < value.size(); ++i) {
        if (value[i] == quote) {
            if (++i == value.size()) return result;
            if (value[i] != quote) error(at, "unexpected text after quoted path");
        }
        result += value[i];
    }
    error(at, "unterminated quoted path");
}

// Use the same base and range rules for $IF, ordinary integers and #nnn.
// A decimal mantissa may exceed 64 bits, so report overflow to the caller.
static u64 integer_part(const Token& at, StringView& rest, bool& overflow) {
    u32 base = 10;
    if (rest.starts_with('$')) base = 16;
    if (rest.starts_with('&')) base = 8;
    if (rest.starts_with('%')) base = 2;
    if (base != 10) rest.remove_prefix(1);
    u64 value = 0;
    usize i = 0;
    for (; i != rest.size(); ++i) {
        char c = rest[i];
        if (c == '_' && i) continue;
        u32 n = digit(c) ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10
                : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 16;
        if (n >= base) break;
        if (value > (~u64{0} - n) / base) overflow = true;
        value = value * base + n;
    }
    if (!i || (i < rest.size() && digit(rest[i])))
        error(at, "invalid base-" + std::to_string(base) + " number");
    rest.remove_prefix(i);
    return value;
}

// $IFOPT queries the same bit that a setting directive changes.
static Optional<bool> switch_flag(Mode& m, StringView key, const Token* at = nullptr, StringView arg = {}) {
#define OPTION(test, field) if (test) { if (at) m.field = flag(*at, arg); return bool(m.field); }
    OPTION(key == "b" || key == "booleval", bool_complete)
    OPTION(key == "c" || key == "assertions", assertions)
    OPTION(key == "h" || key == "longstrings", long_strings)
    OPTION(key == "i" || key == "iochecks", io_check)
    OPTION(key == "j" || key == "writeableconst" || key == "writableconst", writable_const)
    OPTION(key == "q" || key == "overflowchecks", overflow_check)
    OPTION(key == "r" || key == "rangechecks", range_check)
    OPTION(key == "t" || key == "typedaddress", typed_address)
    OPTION(key == "x" || key == "extendedsyntax", extended_syntax)
    OPTION(key == "pointermath", pointer_math)
    OPTION(key == "scopedenums", scoped_enums)
    OPTION(key == "inline", inlining)
    OPTION(key == "legacypc24", pc24)
    OPTION(key == "pc24compact", compact)
    OPTION(key == "delphiorder", delphi_order)
    OPTION(key == "delphiinteger32", integer32)
#undef OPTION
    return {};
}

// Boolean conditional directives are evaluated as they are encountered.
// Type-dependent layout checks are passed to the declaration parser instead.
struct Condition {
    const Token& at;
    const StringSet& defines;
    StringView rest;
    unsigned depth = 0;
    bool needs_types = false;

    bool accept(StringView word) {
        rest = trim(rest);
        if (!rest.starts_with(word)) return false;
        if (letter(word.back()) && rest.size() > word.size()
            && (letter(rest[word.size()]) || digit(rest[word.size()]))) return false;
        rest.remove_prefix(word.size());
        return true;
    }
    void expect(StringView word) {
        if (!accept(word)) error(at, "expected '" + String(word) + "' in $IF");
    }
    String identifier() {
        rest = trim(rest);
        if (rest.empty() || !letter(rest.front())) error(at, "expected symbol in $IF");
        usize n = 1;
        while (n < rest.size() && (letter(rest[n]) || digit(rest[n]))) ++n;
        String result(rest.substr(0, n));
        rest.remove_prefix(n);
        return result;
    }
    i64 size_of(const String& name) {
        if (name == "byte" || name == "shortint" || name == "char" || name == "boolean") return 1;
        if (name == "word" || name == "smallint" || name == "widechar") return 2;
        if (name == "integer" || name == "cardinal" || name == "single" || name == "longint") return 4;
        if (name == "int64" || name == "qword" || name == "double" || name == "extended" || name == "cextended")
            return 8;
        if (name == "pointer" || name == "nativeint" || name == "nativeuint" || name == "ptrint" || name == "ptruint")
            return arch_info.ptr_size;
        needs_types = true;
        return 0;
    }
    i64 primary() {
        if (++depth > 128) error(at, "conditional expression too deep");
        i64 value;
        if (accept("not")) value = !primary();
        else if (accept("-")) value = i64(0 - u64(primary()));
        else if (accept("(")) {
            value = expression();
            expect(")");
        } else if (accept("defined")) {
            bool parens = accept("(");
            value = defines.contains(identifier());
            if (parens) expect(")");
        } else if (accept("sizeof")) {
            expect("(");
            value = size_of(identifier());
            expect(")");
        } else if (accept("true")) value = 1;
        else if (accept("false")) value = 0;
        else if (!rest.empty() && number_start(rest.front())) {
            bool overflow = false;
            value = i64(integer_part(at, rest, overflow));
            if (overflow) error(at, "integer literal exceeds 64 bits");
        } else error(at, "unsupported $IF condition near '" + String(rest) + "'");
        --depth;
        return value;
    }
    i64 product() {
        i64 result = primary();
        for (;;) {
            if (accept("and")) result &= primary();
            else if (accept("*")) result = i64(u64(result) * u64(primary()));
            else break;
        }
        return result;
    }
    i64 sum() {
        i64 result = product();
        for (;;) {
            if (accept("or")) result |= product();
            else if (accept("xor")) result ^= product();
            else if (accept("+")) result = i64(u64(result) + u64(product()));
            else if (accept("-")) result = i64(u64(result) - u64(product()));
            else break;
        }
        return result;
    }
    i64 expression() {
        i64 left = sum();
        if (accept("=")) return left == sum();
        if (accept("<>")) return left != sum();
        if (accept("<=")) return left <= sum();
        if (accept(">=")) return left >= sum();
        if (accept("<")) return left < sum();
        if (accept(">")) return left > sum();
        return left;
    }
    bool evaluate() {
        bool result = expression();
        if (!trim(rest).empty()) error(at, "unexpected text in $IF: " + String(rest));
        return result;
    }
};

struct Input {
    Scanner& scanner;
    const String* path;
    StringView source;
    usize pos = 0;
    u32 line = 1, column = 1;

    char peek(usize delta = 0) const { return pos + delta < source.size() ? source[pos + delta] : 0; }
    bool done() const { return pos == source.size(); }
    char take() {
        char c = source[pos++];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && peek() == '\n') ++pos;
            ++line;
            column = 1;
        } else ++column;
        return c;
    }
    Token here(const Mode& mode) const {
        Token tok;
        tok.file = path;
        tok.line = line;
        tok.column = column;
        tok.mode = mode;
        return tok;
    }
    StringView since(usize begin) const { return source.substr(begin, pos - begin); }

    u64 number(Token& tok, bool character) {
        usize start = pos;
        StringView rest = source.substr(start);
        bool overflow = false;
        u64 value = integer_part(tok, rest, overflow);
        pos = source.size() - rest.size();
        column += u32(pos - start);
        if (!character && digit(source[start])) {
            if (peek() == '.' && digit(peek(1))) {
                take();
                while (digit(peek()) || peek() == '_') take();
                tok.kind = TK::Real;
            }
            if (peek() == 'e' || peek() == 'E') {
                take();
                if (peek() == '+' || peek() == '-') take();
                if (!digit(peek())) error(tok, "expected digit in real exponent");
                while (digit(peek()) || peek() == '_') take();
                tok.kind = TK::Real;
            }
            if (tok.kind == TK::Real) {
                String digits;
                for (char c : since(start))
                    if (c != '_') digits += c;
                tok.word = scanner.literal(digits);
                return 0;
            }
        }
        if (overflow) error(tok, "integer literal exceeds 64 bits");
        if (!character) {
            tok.kind = TK::Integer;
            if (pos == start + 1) tok.word = scanner.literal(since(start));
            else tok.word = scanner.literal(std::to_string(value));
        }
        return value;
    }
    void text(Token& tok) {
        tok.kind = TK::Text;
        String value;
        while (peek() == '\'' || peek() == '#') {
            // Adjacent components share a token but each can fail separately.
            Token part = here(tok.mode);
            if (take() == '#') {
                if (!number_start(peek())) error(part, "expected character code after '#'");
                u64 code = number(part, true);
                if (code >= 0xd800 && code <= 0xdbff && peek() == '#') {
                    Token second = here(tok.mode);
                    take();
                    u64 low = number(second, true);
                    if (low < 0xdc00 || low > 0xdfff) error(second, "expected low surrogate");
                    code = 0x10000 + (code - 0xd800) * 1024 + low - 0xdc00;
                }
                if (code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
                    error(part, "invalid character code");
                // #nnn can spell an individual byte of a UTF-8 string.
                if (code < 256) value += char(code);
                else put_utf8(value, u32(code));
            } else {
                for (;;) {
                    if (done() || peek() == '\r' || peek() == '\n') error(part, "unterminated Pascal string");
                    char c = take();
                    if (c == '\'') {
                        if (peek() != '\'') break;
                        take();
                    }
                    value += c;
                }
            }
        }
        tok.word = scanner.literal(value);
    }
    void token(Token& tok) {
        char c = peek(), next = peek(1);
        if (letter(c) || (c == '&' && letter(next))) {
            tok.escaped = c == '&';
            if (tok.escaped) take();
            usize start = pos;
            while (letter(peek()) || digit(peek())) take();
            tok.kind = TK::Id;
            tok.word = scanner.identifier(since(start));
        } else if (number_start(c)) number(tok, false);
        else if (c == '\'' || c == '#') text(tok);
        else if (u8(c) < 32 || u8(c) == 127)
            error(tok, "unexpected control character #" + std::to_string(u8(c)));
        else {
            tok.kind = TK::Symbol;
            usize start = pos;
            take();
            if ((c == '(' && next == '.') || (c == '.' && next == ')')) {
                tok.word = scanner.literal(c == '(' ? "[" : "]");
                take();
            } else if ((c == '<' || c == '>') && c == next) {
                tok.word = scanner.literal(c == '<' ? "shl" : "shr");
                take();
            } else {
                if ((next == '=' && StringView(":+-*/<>").find(c) != StringView::npos)
                    || (c == '<' && next == '>') || (c == '>' && next == '<') || (c == '.' && next == '.'))
                    take();
                else if (StringView("+-*/=<>;:.(),[]@^").find(c) == StringView::npos)
                    error(tok, "unexpected character '" + String(1, c) + "'");
                tok.word = scanner.literal(since(start));
            }
        }
    }
};

struct Branch {
    Token at;
    bool parent, taken, saw_else = false;
    String assertion, message;
};

// A state is shared by textual includes but never by separate units.
struct State {
    Scanner& scanner;
    const String& unit;
    Vec<Token> tokens;
    StringSet defines;
    Mode mode;
    Vec<Mode> saved;
    Vec<Branch> branches;
    bool active = true;

    void dialect(const Token& at, const String& name) {
        if (name != "delphi" && name != "objfpc" && name != "fpc")
            error(at, "unsupported Pascal mode '" + name + "'");
        mode.delphi = name == "delphi";
        mode.statement_expressions = mode.delphi;
        mode.type_inquiry = name == "objfpc";
        mode.record_composition = false;
        mode.long_strings = mode.delphi;
        mode.pointer_math = !mode.delphi;
        mode.enum_size = mode.delphi ? 1 : 4;
        mode.pack_set = mode.delphi ? 1 : 0;
        defines.erase("fpc_delphi");
        defines.erase("fpc_objfpc");
        defines.erase("fpc_fpc");
        defines.insert("fpc_" + name);
    }

    State(Scanner& s, const Token& at) : scanner(s), unit(*at.file) {
        defines = {"fpc", "ftlpas", "endian_little", "fpc_little_endian", "conditionalexpressions"};
        defines.insert(os());
        defines.insert("cpu" + cpu());
        defines.insert(arch_info.ptr_size == 8 ? "cpu64" : "cpu32");
        if (target_is_x64) defines.insert("cpuamd64");
        if (target_os_macos || target_os_linux) defines.insert("unix");
        if (target_os_macos) defines.insert("macosx");
        if (target_os_windows) {
            defines.insert("mswindows");
            defines.insert("windows");
        }
        dialect(at, fold(s.options.mode));
        for (const String& sym : s.options.defines) defines.insert(fold(sym));
        for (const String& sym : s.options.undefines) defines.erase(fold(sym));
    }

    bool test(const Token& at, StringView cmd, const String& arg, String* deferred = nullptr) {
        if (arg.empty()) error(at, "expected conditional expression");
        if (cmd == "ifdef" || cmd == "ifndef") {
            check_symbol(at, arg);
            return defines.contains(arg) == (cmd == "ifdef");
        }
        if (cmd == "ifopt") {
            if (arg.size() == 2) {
                if (auto option = switch_flag(mode, StringView(arg).substr(0, 1)))
                    return *option == flag(at, StringView(arg).substr(1));
            }
            error(at, "unsupported $IFOPT switch '" + arg + "'");
        }
        Condition condition{at, defines, arg};
        bool result = condition.evaluate();
        if (condition.needs_types) {
            if (!deferred) error(at, "type-dependent $ELSEIF is unsupported");
            *deferred = arg;
            return false;
        }
        return result;
    }
    void include(Token at, const String& name, unsigned depth) {
        if (name.empty()) error(at, "expected include filename");
        if (name.front() == '%' && name.back() == '%') {
            String symbol = fold(name);
            at.kind = TK::Text;
            if (symbol == "%fpctargetcpu%" || symbol == "%fpctarget%") at.word = scanner.literal(cpu());
            else if (symbol == "%fpctargetos%") at.word = scanner.literal(os());
            else if (symbol == "%fpcversion%") at.word = scanner.literal("FTLPas");
            else if (symbol == "%file%") at.word = scanner.literal(*at.file);
            else if (symbol == "%line%") at.word = scanner.literal(std::to_string(at.line));
            else error(at, "unsupported include variable " + name);
            tokens.push_back(std::move(at));
            return;
        }
        if (depth >= 64) error(at, "include nesting exceeds 64 files");
        String path = lookup(scanner, directory(*at.file), name);
        if (path.empty()) {
            for (const String& dir : scanner.options.include_dirs) {
                path = lookup(scanner, dir, name);
                if (!path.empty()) break;
            }
        }
        String body;
        auto* bytes = path.empty() ? nullptr : source_file(path, body);
        if (!bytes) error(at, "cannot read include '" + name + "'");
        file(path, *bytes, depth + 1);
    }

    void directive(Token at, StringView raw, unsigned depth) {
        raw = trim(raw);
        if (raw.empty()) error(at, "expected compiler directive after '$'");
        if (raw.find('\0') != StringView::npos) error(at, "NUL in compiler directive");
        usize n = 0;
        while (n < raw.size() && !space(raw[n]) && raw[n] != '(' && raw[n] != '+' && raw[n] != '-') ++n;
        String cmd = fold(raw.substr(0, n));
        StringView value = trim(raw.substr(n));
        String arg = fold(value);
        if (!branches.empty() && !branches.back().assertion.empty() && cmd != "endif" && cmd != "ifend") {
            auto& b = branches.back();
            if ((cmd != "fatal" && cmd != "error") || !b.message.empty())
                error(at, "only $FATAL is supported inside a type-dependent $IF");
            b.message = String(value);
            return;
        }
        if (cmd == "if" || cmd == "ifdef" || cmd == "ifndef" || cmd == "ifopt") {
            Branch branch{at, active, false, false, {}, {}};
            active = active && test(at, cmd, arg, &branch.assertion);
            if (!branch.assertion.empty()) branch.assertion = String(value);
            branch.taken = active;
            branches.push_back(std::move(branch));
        } else if (cmd == "else" || cmd == "elseif") {
            if (branches.empty()) error(at, "unmatched $" + cmd);
            auto& b = branches.back();
            if (b.saw_else) error(at, "unexpected $" + cmd + " after $ELSE");
            b.saw_else = cmd == "else";
            active = b.parent && !b.taken && (b.saw_else || test(at, cmd, arg));
            b.taken |= active;
        } else if (cmd == "endif" || cmd == "ifend") {
            if (branches.empty()) error(at, "unmatched $" + cmd);
            Branch b = take_back(branches);
            active = b.parent;
            if (!b.assertion.empty()) {
                if (b.message.empty()) error(b.at, "expected $FATAL after type-dependent $IF");
                b.at.kind = TK::Assert;
                scanner.assertions.emplace_back(new Lexeme{std::move(b.assertion), std::move(b.message)});
                b.at.word = scanner.assertions.back().get();
                tokens.push_back(std::move(b.at));
            }
        } else if (!active) return;
        else if (cmd == "define" || cmd == "undef") {
            check_symbol(at, arg);
            if (cmd == "define") defines.insert(arg);
            else defines.erase(arg);
        } else if (cmd == "include" || (cmd == "i" && arg != "+" && arg != "-")) {
            include(at, path_argument(at, value), depth);
        } else if (cmd == "unitpath") {
            String path = path_argument(at, value);
            if (path.empty()) error(at, "expected directory in $UNITPATH");
            scanner.unit_paths[unit].push_back(join(directory(*at.file), path));
        } else if (cmd == "fatal" || cmd == "error") error(at, String(value));
        else if (cmd == "mode") dialect(at, arg);
        else if (cmd == "push") saved.push_back(mode);
        else if (cmd == "pop") {
            if (saved.empty()) error(at, "$POP without $PUSH");
            mode = take_back(saved);
        } else if (cmd == "packset") {
            if (arg == "default" || arg == "normal" || arg == "fixed") mode.pack_set = 0;
            else if (arg == "1" || arg == "2" || arg == "4" || arg == "8") mode.pack_set = arg.front() - '0';
            else error(at, "invalid set packing");
        } else if (cmd == "z" || cmd == "z1" || cmd == "z2" || cmd == "z4"
                || cmd == "minenumsize" || cmd == "packenum") {
            if (cmd.size() == 2) arg = cmd.substr(1);
            if (arg == "1" || arg == "-") mode.enum_size = 1;
            else if (arg == "2") mode.enum_size = 2;
            else if (arg == "4" || arg == "+" || arg == "c") mode.enum_size = 4;
            else if (arg == "default") mode.enum_size = mode.delphi ? 1 : 4;
            else error(at, "invalid enum packing");
        } else if (cmd == "a" || cmd == "a1" || cmd == "a2" || cmd == "a4" || cmd == "a8"
                || cmd == "a16" || cmd == "align" || cmd == "packrecords") {
            if (cmd.starts_with('a') && cmd != "a" && cmd != "align") arg = cmd.substr(1);
            if (arg == "1" || arg == "-" || arg == "off") mode.alignment = 1;
            else if (arg == "2") mode.alignment = 2;
            else if (arg == "4") mode.alignment = 4;
            else if (arg == "8" || arg == "c" || arg == "+" || arg == "on" || arg == "default") mode.alignment = 8;
            else if (arg == "16") mode.alignment = 16;
            else error(at, "invalid record alignment");
        } else if (cmd == "r" && arg != "+" && arg != "-") {
            // Resource files are a linker concern.
        } else if (cmd == "inline" && arg == "auto") mode.inlining = true;
        else if (switch_flag(mode, cmd, &at, arg)) return;
        else if (cmd == "codepage" && arg != "utf8" && arg != "utf-8" && arg != "65001")
            error(at, "only UTF-8 source is supported");
        else if (cmd == "modeswitch") {
            bool enabled = !arg.ends_with('-');
            if (!enabled || arg.ends_with('+')) arg.pop_back();
            if (arg == "typeinquiry") mode.type_inquiry = enabled;
            else if (arg == "statementexpressions") mode.statement_expressions = enabled;
            else if (arg == "recordcomposition") mode.record_composition = enabled;
            // These extensions are already enabled by the parser in every
            // supported dialect. Do not silently accept disabling them.
            else if (enabled && (arg == "out" || arg == "result" || arg == "exceptions")) return;
            else if (arg != "objectivec1" && arg != "advancedrecords" && arg != "nestedprocvars")
                error(at, "unsupported mode switch '" + arg + "'");
        } else if (cmd != "codepage" && cmd != "apptype" && cmd != "imagebase" && cmd != "asmmode"
                 && cmd != "setpeflags" && cmd != "optimization" && cmd != "excessprecision"
                 && cmd != "linkframework" && cmd != "linklib" && cmd != "warn" && cmd != "warnings"
                 && cmd != "notes" && cmd != "hints" && cmd != "o" && cmd != "d")
            error(at, "unsupported compiler directive $" + String(raw));
    }

    void comment(Input& input, const Token& at, unsigned depth) {
        bool brace = input.take() == '{';
        if (!brace) input.take();
        bool is_directive = input.peek() == '$';
        if (is_directive) input.take();
        usize start = input.pos;
        unsigned level = 1;
        while (!input.done()) {
            char c = input.take();
            if (c == '}' && brace) {
                if (--level == 0) {
                    if (is_directive) directive(at, input.source.substr(start, input.pos - start - 1), depth);
                    return;
                }
            } else if (c == '*' && !brace && input.peek() == ')') {
                input.take();
                if (--level == 0) {
                    if (is_directive) directive(at, input.source.substr(start, input.pos - start - 2), depth);
                    return;
                }
            } else if (!is_directive && !mode.delphi && (brace ? c == '{' : c == '(' && input.peek() == '*')) {
                if (!brace) input.take();
                ++level;
            }
        }
        error(at, is_directive ? "unterminated compiler directive" : "unterminated Pascal comment");
    }

    void file(const String& path, const String& source, unsigned depth) {
        Input input{scanner, arena().make<String>(path), source};
        if (source.starts_with("\xef\xbb\xbf")) input.pos = 3;
        if (!depth) tokens.reserve(source.size() / 4 + 1);
        while (!input.done()) {
            char c = input.peek(), next = input.peek(1);
            if (space(c)) {
                input.take();
                continue;
            }
            if (c == '/' && next == '/') {
                while (!input.done() && input.peek() != '\n' && input.peek() != '\r') input.take();
                continue;
            }
            Token tok = input.here(mode);
            if (c == '{' || (c == '(' && next == '*')) {
                comment(input, tok, depth);
            } else if (!active) {
                if (!branches.empty() && !branches.back().assertion.empty())
                    error(tok, "only $FATAL is supported inside a type-dependent $IF");
                input.take();
                if (c == '\'') {
                    while (!input.done() && input.peek() != '\n' && input.peek() != '\r')
                        if (input.take() == '\'') break;
                }
            } else {
                input.token(tok);
                tokens.push_back(std::move(tok));
            }
        }
        if (!depth) {
            if (!branches.empty()) error(branches.back().at, "unterminated conditional directive");
            tokens.push_back(input.here(mode));
        }
    }
};

} // namespace scan_impl

String Scanner::find_unit(const String& name, const String& from, const String& explicit_path) {
    auto find_in = [&](const String& dir) -> String {
        if (!explicit_path.empty()) return scan_impl::lookup(*this, dir, explicit_path);
        for (const char* suffix : {".pas", ".pp", ".p"}) {
            String result = scan_impl::lookup(*this, dir, name + suffix);
            if (!result.empty()) return result;
        }
        return {};
    };
    String result = find_in(scan_impl::directory(from));
    if (!result.empty()) return result;
    auto local = unit_paths.find(from);
    if (local != unit_paths.end()) {
        for (const String& dir : local->second) {
            result = find_in(dir);
            if (!result.empty()) return result;
        }
    }
    for (const String& dir : options.unit_dirs) {
        result = find_in(dir);
        if (!result.empty()) return result;
    }
    return {};
}

Vec<Token> Scanner::scan_text(const String& path, const String& source) {
    Token start;
    start.file = &path;
    start.line = start.column = 1;
    scan_impl::State state(*this, start);
    state.file(path, source, 0);
    return std::move(state.tokens);
}

Vec<Token> Scanner::scan(const String& path) {
    String source;
    auto* bytes = scan_impl::source_file(path, source);
    if (!bytes) fatal_printf("cannot read Pascal file '%s'", path.c_str());
    return scan_text(path, *bytes);
}

} // namespace Ftl::Pascal
