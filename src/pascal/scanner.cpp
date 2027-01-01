// MIT License, see LICENSE
#include "pascal/scanner.h"
#include "pascal/order.h"
#include "front/lexer.h"
#include "plugin/plugin.h"
#include "support/diag.h"
#include "support/track.h"

#include <charconv>
#include <dirent.h>
#include <sys/stat.h>

namespace Ftl::Pascal {

static SrcLoc source_location(const Token& at) {
    // Load source lines on demand to avoid duplicating every unit for diagnostics.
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

thread_local HeldReports* HeldReports::active = nullptr;
HeldReports::HeldReports() {
    for (usize i = 0; i < enabled.size(); ++i) enabled[i] = warn_on(Warn(i));
}
void HeldReports::print() {
    // The generated C++ is compiled without warnings of its own.
    const bool quiet = diag_no_warnings();
    diag_set_no_warnings(false);
    auto context = exchange(diag_ctx, {});
    for (const auto& report : exchange(reports, {})) report();
    diag_ctx = context;
    diag_set_no_warnings(quiet);
}
bool warns(Warn kind) { return HeldReports::active ? HeldReports::active->enabled[usize(kind)] : warn_on(kind); }
bool failed() { return HeldReports::active ? HeldReports::active->failed : diag_errors() != 0; }

static void report(Function<void()> print) {
    if (auto* held = HeldReports::active) held->reports.push_back(std::move(print));
    else print();
}

[[noreturn]] void error(const Token& at, const String& message, const Token* related,
                        const String& note, const String& help) {
    if (Quiet::depth) throw Error{};
    Diagnostic d;
    d.message = message;
    d.help = help;
    Token other{};
    if (related && related->file && !related->file->starts_with('<')) other = *related;
    report([=] mutable {
        d.loc = source_location(at);
        if (at.kind == TK::Id || at.kind == TK::Symbol) {
            d.has_span = true;
            d.span_at = d.loc;
            d.span_len = u32(at.text().size()) + at.escaped;
        }
        if (other.file) d.notes.emplace_back(DiagNote::Plain, source_location(other), note, String(), u32(other.text().size()));
        diag_report(std::move(d));
    });
    if (HeldReports::active) HeldReports::active->failed = true;
    throw Error{};
}

void warn_at(Warn kind, const Token& at, const String& message) {
    if (!warns(kind) || !at.file || at.file->starts_with('<')) return;
    if (Quiet::discard) throw Error{};
    if (Quiet::depth) return;
    report([=] {
        auto loc = source_location(at);
        diag_span(loc, u32(at.text().size()) + at.escaped);
        warning(kind, loc, "{}", message);
    });
}

u64 Words::hash(StringView text) {
    u64 h = 0xcbf29ce484222325 ^ text.size();
    for (u8 c : text) h = (h ^ c) * 0x100000001b3;
    return h ^ h >> 29;
}

Words::Words() {
    for (int c = 0; c < 256; ++c) {
        single[c] = nullptr;
        char text = char(c);
        single[c] = literal({&text, 1});
    }
}

Words::~Words() {
    for (auto* table : {&names, &literals})
        for (usize i = 0; i < size; ++i)
            for (const Lexeme* word = (*table)[i]; word;) delete std::exchange(word, word->next);
}

const Lexeme* Words::find(const Lexeme* first, const Lexeme* last, u64 hash, StringView text) {
    for (; first != last; first = first->next)
        if (first->hash == hash && first->bytes() == text) return first;
    return nullptr;
}

// Published lexemes have stable addresses.
static const Lexeme* insert(std::atomic<const Lexeme*>& bucket, Lexeme* word, const Lexeme* seen, auto&& find) {
    for (;;) {
        word->next = seen;
        if (bucket.compare_exchange_weak(word->next, word, std::memory_order_release, std::memory_order_acquire)) return word;
        // Recheck only entries inserted since the last lookup.
        const Lexeme* now = word->next;
        if (auto* other = find(now, seen)) {
            delete word;
            return other;
        }
        seen = now;
    }
}

const Lexeme* Words::identifier(StringView name) {
    u64 h = hash(name);
    auto& bucket = names[h % size];
    const Lexeme* seen = bucket.load(std::memory_order_acquire);
    if (auto* word = find(seen, nullptr, h, name)) return word;
    auto* word = new Lexeme{fold(name), String(name), h};
    if (word->text != word->spelling) {
        word->folded = identifier(word->text);
        word->nesting = word->folded->nesting;
    } else if (name == "begin" || name == "case" || name == "try" || name == "asm") word->nesting = 1;
    else if (name == "end") word->nesting = -1;
    else if (name == "record") word->nesting = Lexeme::record;
    return insert(bucket, word, seen, [&](auto* a, auto* b) { return find(a, b, h, name); });
}

const Lexeme* Words::literal(StringView text) {
    // Punctuation and single decimal digits make up most literal tokens.
    if (text.size() == 1 && single[u8(text[0])]) return single[u8(text[0])];
    u64 h = hash(text);
    auto& bucket = literals[h % size];
    const Lexeme* seen = bucket.load(std::memory_order_acquire);
    if (auto* word = find(seen, nullptr, h, text)) return word;
    return insert(bucket, new Lexeme{String(text), {}, h}, seen,
                  [&](auto* a, auto* b) { return find(a, b, h, text); });
}

bool Words::has_identifier(StringView name) const {
    u64 h = hash(name);
    for (const Lexeme* word = names[h % size].load(std::memory_order_acquire); word; word = word->next)
        if (word->hash == h && word->bytes() == name) return true;
    return false;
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
    String stamp = Track::on() ? Track::stat_sig(path.c_str(), true) : String();
    if (!read_regular_file(path, storage)) return nullptr;
    Track::read(path, storage, stamp);
    return &storage;
}

// Keep the original filename for diagnostics even when uses clauses on
// case-sensitive filesystems differ from the actual spelling.
static String lookup(Scanner& scan, const String& dir, String name) {
    for (char& c : name)
        if (c == '\\') c = '/';
    String exact = join(dir, name);
    auto entry_of = [&](const String& path, const String& key) {
        String entry;
        {
            std::lock_guard<std::mutex> guard(scan.directory_lock);
            entry = Track::folded_name(scan.directories, path, key);
        }
        if (Track::on()) Track::add(Track::Folded, path + "/" + key, entry);
        return entry;
    };
    // Use the cached directory listing to skip filesystem probes for missing files.
    if (name.find('/') == String::npos && entry_of(dir, fold(name)).empty()) return {};
    if (regular(exact)) return exact;
    if (name.find('/') != String::npos) Track::probe(exact);
    String path = name.starts_with('/') ? "/" : dir;
    for (usize start = 0; start < name.size();) {
        usize end = name.find('/', start);
        String piece = name.substr(start, end - start);
        if (piece == "..") path = join(path, piece);
        else if (!piece.empty() && piece != ".") {
            String entry = entry_of(path, fold(piece));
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

// Win32 .res records are portable little-endian data, not native structs.
// Keep descriptor reads inside the variable-size part of the header.
static void read_resources(Vec<Resource>& resources, const Token& at, const String& path, StringView data) {
    constexpr u8 signature[32] = {0,0,0,0,32,0,0,0,255,255,0,0,255,255};
    usize pos = 0;
    auto fail = [&](const char* reason) {
        error(at, "invalid compiled resource '" + path + "' at byte " + std::to_string(pos) + ": " + reason);
    };
    if (data.size() < sizeof signature || memcmp(data.data(), signature, sizeof signature))
        fail("expected Win32 .res header");
    pos = sizeof signature;
    auto word = [&](usize offset) -> u16 { return u8(data[offset]) | (u16(u8(data[offset+1])) << 8); };
    auto dword = [&](usize offset) -> u32 { return word(offset) | (u32(word(offset+2)) << 16); };
    while (pos < data.size()) {
        if (data.size() - pos < 8) fail("truncated record");
        usize size = dword(pos), header = dword(pos + 4);
        if (header < 28 || (header & 3) || header > data.size() - pos) fail("invalid header size");
        usize payload = pos + header, end = payload - 16;
        if (size > data.size() - payload) fail("truncated payload");
        pos += 8;
        auto next = [&]() {
            if (pos >= end) fail("truncated type or name");
            pos += 2;
            return word(pos - 2);
        };
        auto descriptor = [&]() -> String {
            u32 ch = next();
            if (ch == 0xffff) return "#" + std::to_string(next());
            String value;
            for (; ch; ch = next()) {
                if (ch >= 0xd800 && ch <= 0xdfff) {
                    u32 low = next();
                    if (ch >= 0xdc00 || low < 0xdc00 || low >= 0xe000) fail("invalid UTF-16");
                    ch = 0x10000 + ((ch - 0xd800) << 10) + (low - 0xdc00);
                }
                put_utf8(value, ch);
            }
            // A literal name beginning with '#' is distinct from an ordinal.
            if (value.starts_with('#')) value.insert(0, "#");
            return fold(value);
        };
        auto type = descriptor(), name = descriptor();
        if (end - pos >= 4) fail("unexpected bytes after name");
        resources.push_back({at, std::move(type), std::move(name), word(end+6),
                                  String(data.substr(payload, size))});
        pos = payload + size;
        if (pos != data.size()) {
            usize padding = (4 - (size & 3)) & 3;
            if (padding > data.size() - pos) fail("truncated padding");
            pos += padding;
        }
    }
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

// FPC reads one word in $DEFINE and $IFDEF. It can start with a digit,
// and only a := immediately following that word introduces a macro body.
static StringView conditional_symbol(const Token& at, StringView text) {
    usize n = 0;
    while (n < text.size() && (letter(text[n]) || digit(text[n]))) ++n;
    if (!n) error(at, "expected conditional symbol");
    return text.substr(0, n);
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
    OPTION(key == "v" || key == "varstringchecks", var_string_checks)
    // Keep $IFOPT in sync with the source hint. The native backend
    // selects frame pointers for the target as a whole.
    OPTION(key == "w" || key == "stackframes", stack_frames)
    OPTION(key == "x" || key == "extendedsyntax", extended_syntax)
    OPTION(key == "pointermath", pointer_math)
    OPTION(key == "scopedenums", scoped_enums)
    OPTION(key == "coperators", c_operators)
    OPTION(key == "m" || key == "typeinfo", published)
    OPTION(key == "inline", inlining)
    OPTION(key == "excessprecision", excess_precision)
    OPTION(key == "legacypc24", pc24)
    OPTION(key == "pc24compact", compact)
    OPTION(key == "delphiorder", delphi_order)
    OPTION(key == "delphiinteger32", integer32)
#undef OPTION
    return {};
}

// Lexer-only settings.
struct Lexical {
    static constexpr u16 trim_all = 0xffff;
    bool multiline = true, macros = false, goto_labels = true;
    bool strict_utf8 = false;
    bool legacy_ifend = false; // require $IFEND for $IF and $ENDIF otherwise
    bool trim_auto = false; // strip continuation lines to the opening quote's column
    u16 trim = 0; // leading blanks to drop from each continuation line
    StringView newline = "\n"; // replacement line ending, empty to preserve the original
    bool operator==(const Lexical&) const = default;
};

struct Input {
    Words& words;
    const String* path;
    StringView source;
    usize pos = 0;
    u32 line = 1, column = 1;
    const Lexical* lexical = nullptr;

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
                tok.word = words.literal(digits);
                return 0;
            }
        }
        if (overflow) error(tok, "integer literal exceeds 64 bits");
        if (!character) {
            tok.kind = TK::Integer;
            if (pos == start + 1) tok.word = words.literal(since(start));
            else if (!digit(source[start]) && value > INT64_MAX)
                tok.word = words.literal(std::to_string(i64(value)));
            else tok.word = words.literal(std::to_string(value));
        }
        return value;
    }
    void line_end(String& value) {
        usize start = pos;
        take();
        value += lexical->newline.empty() ? since(start) : lexical->newline;
    }
    bool at_line_end() const { return peek() == '\r' || peek() == '\n'; }

    // Multiline backtick strings escape a backtick by doubling it.
    void backtick(const Token& start, String& value) {
        auto trim = [&] {
            for (u32 n = lexical->trim_auto ? start.column : lexical->trim; n && (peek() == ' ' || peek() == '\t'); --n) take();
        };
        take();
        trim();
        for (;;) {
            if (done()) error(start, "unterminated multiline string");
            if (at_line_end()) {
                line_end(value);
                trim();
                continue;
            }
            char c = take();
            if (c == '`') {
                if (peek() != '`') return;
                take();
            }
            value += c;
        }
    }

    // An odd run of at least three quotes opens a text block. Strip the
    // closing delimiter's indentation and both outer line breaks.
    usize block_quotes() const {
        usize n = 0;
        while (peek(n) == '\'') ++n;
        char next = peek(n);
        return n > 2 && n % 2 && (next == '\r' || next == '\n') ? n : 0;
    }
    void block(const Token& start, usize quotes, String& value) {
        for (usize i = 0; i < quotes; ++i) take();
        take();
        struct Line { usize at, size; u32 number; };
        Vec<Line> lines;
        usize indent = 0;
        for (;;) {
            usize from = pos, blanks = 0;
            u32 number = line;
            while (peek() == ' ' || peek() == '\t') take(), ++blanks;
            usize n = 0;
            while (n <= quotes && peek(n) == '\'') ++n;
            if (n == quotes) {
                while (n--) take();
                indent = blanks;
                break;
            }
            while (!done() && !at_line_end()) take();
            if (done()) error(start, "unterminated multiline string");
            lines.push_back({from, pos - from, number});
            take();
        }
        for (usize i = 0; i < lines.size(); ++i) {
            StringView text = source.substr(lines[i].at, lines[i].size);
            for (usize n = 0; n < min(indent, text.size()); ++n)
                if (text[n] != ' ' && text[n] != '\t') {
                    Token bad = start;
                    bad.line = lines[i].number;
                    bad.column = u32(n + 1);
                    error(bad, "line is indented less than the end of the multiline string", &start, "string starts here");
                }
            if (i) value += lexical->newline.empty() ? StringView("\n") : lexical->newline;
            value += text.substr(min(indent, text.size()));
        }
    }
    void text(Token& tok) {
        tok.kind = TK::Text;
        String value;
        bool utf8 = false, bytes = false;
        while (peek() == '\'' || peek() == '#' || peek() == '^' || (peek() == '`' && lexical && lexical->multiline)) {
            // Adjacent components share a token but each can fail separately.
            Token part = here(tok.mode);
            if (peek() == '^') {
                take();
                if (done() || at_line_end()) error(part, "expected a control character after '^'");
                char c = take();
                if (c >= 'a' && c <= 'z') c -= 32;
                value += char(c ^ 64);
                continue;
            }
            if (peek() == '#') {
                take();
                if (!number_start(peek())) error(part, "expected character code after '#'");
                u64 code = number(part, true);
                if (code > 0x10ffff) error(part, "invalid character code");
                // Keep lone UTF-16 code units for WideChar literals. Encode a
                // valid pair together so its UTF-8 spelling stays canonical.
                if (code >= 0xd800 && code <= 0xdbff && peek() == '#' && number_start(peek(1))) {
                    usize start = pos;
                    Token second = here(tok.mode);
                    take();
                    u64 low = number(second, true);
                    if (low >= 0xdc00 && low <= 0xdfff)
                        code = 0x10000 + (code - 0xd800) * 1024 + low - 0xdc00;
                    else {
                        pos = start;
                        column = second.column;
                    }
                }
                // #nnn can spell an individual byte of a UTF-8 string.
                if (code < 256) value += char(code);
                else {
                    tok.wide_text = true;
                    put_utf8(value, u32(code));
                }
                continue;
            }
            usize start = value.size();
            if (peek() == '`') backtick(part, value);
            else if (usize quotes = lexical && lexical->multiline ? block_quotes() : 0) block(part, quotes, value);
            else {
                take();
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
            // Validate each quoted part separately. #nnn can spell arbitrary bytes.
            auto* p = reinterpret_cast<const u8*>(value.data() + start);
            auto* end = p + (value.size() - start);
            while (p < end && *p < 128) ++p;
            if (p == end) continue;
            if (Plugin::utf8_invalid(p, end) == usize(end - p)) utf8 = true;
            else if (lexical && lexical->strict_utf8) error(part, "invalid UTF-8 in string literal");
            else bytes = true;
        }
        // Keep legacy source bytes intact unless a character code requires wide text.
        if (utf8 && !bytes) tok.wide_text = true;
        tok.word = words.literal(value);
    }
    void token(Token& tok) {
        char c = peek(), next = peek(1);
        if (letter(c) || (c == '&' && letter(next))) {
            tok.escaped = c == '&';
            if (tok.escaped) take();
            usize start = pos;
            while (letter(peek()) || digit(peek())) take();
            tok.kind = TK::Id;
            tok.word = words.identifier(since(start));
        } else if (number_start(c)) number(tok, false);
        else if (c == '\'' || c == '#' || (c == '`' && lexical && lexical->multiline)) text(tok);
        else if (u8(c) < 32 || u8(c) == 127)
            error(tok, "unexpected control character #" + std::to_string(u8(c)));
        else {
            tok.kind = TK::Symbol;
            usize start = pos;
            take();
            if ((c == '(' && next == '.') || (c == '.' && next == ')')) {
                tok.word = words.literal(c == '(' ? "[" : "]");
                take();
            } else if ((c == '<' || c == '>') && c == next) {
                tok.word = words.literal(c == '<' ? "shl" : "shr");
                take();
            } else {
                if ((next == '=' && StringView(":+-*/<>").find(c) != StringView::npos)
                    || (c == '<' && next == '>') || (c == '>' && next == '<') || (c == '.' && next == '.') || (c == '*' && next == '*'))
                    take();
                else if (StringView("+-*/=<>;:.(),[]@^").find(c) == StringView::npos)
                    error(tok, "unexpected character '" + String(1, c) + "'");
                tok.word = words.literal(since(start));
            }
        }
    }
};

// FPC dialect version exposed to the preprocessor.
static constexpr int fpc_version = 3, fpc_release = 3, fpc_patch = 1;

// Fold preprocessor operands during scanning so deferred conditions
// use the symbol values at the directive's source position.
struct Condition {
    const Token& at;
    const Defines& defines;
    Input input;
    Vec<Token> tokens;
    Token current;
    bool decimal = false;
    bool before_system = false;
    bool undecided = false; // requires parser context
    const UnorderedSet<String>* unsettled = nullptr; // symbols affected by deferred directives
    // Replay the saved tokens during parsing.
    const Vec<Token>* saved = nullptr;
    ConditionOperands* operands = nullptr;
    usize next = 0;

    struct Value {
        // The extra bit distinguishes a positive QWord result from a
        // negative Int64 with the same bits.
        __int128 n;
        Optional<double> real;
        Value(__int128 v = 0) : n(v < 0 ? __int128(i64(v)) : __int128(u64(v))) {}
        static Value fp(double d) {
            Value v;
            v.real = d;
            return v;
        }
        double number() const { return real ? *real : double(n); }
        bool boolean() const { return !real && (n == 0 || n == 1); }
    };

    void read() {
        if (saved) {
            current = (*saved)[next];
            next += next + 1 < saved->size();
            decimal = current.kind == TK::Integer;
            return;
        }
        while (!input.done() && space(input.peek())) input.take();
        current = input.here(at.mode);
        decimal = digit(input.peek());
        if ((input.peek() == '<' || input.peek() == '>') && input.peek(1) == input.peek())
            error(current, "expected 'shl' or 'shr' for a shift in $IF");
        if (!input.done()) input.token(current);
    }

    void advance() {
        tokens.push_back(current);
        read();
    }

    bool accept(StringView word) {
        if (current.text() != word || current.kind == TK::Text) return false;
        advance();
        return true;
    }

    void expect(StringView word) {
        if (!accept(word)) error(current, "expected '" + String(word) + "' in $IF");
    }

    const String& identifier() {
        if (current.kind != TK::Id) error(current, "expected symbol in $IF");
        const String& name = current.text();
        advance();
        return name;
    }

    i64 size_of(const String& name) {
        if (name == "char" && at.mode.unicode_strings) return 2;
        if (name == "byte" || name == "shortint" || name == "char" || name == "ansichar" ||
            name == "boolean" || name == "int8" || name == "uint8" || name == "bytebool") return 1;
        if (name == "word" || name == "smallint" || name == "widechar" || name == "unicodechar" ||
            name == "int16" || name == "uint16" || name == "wordbool") return 2;
        if (name == "integer" || name == "cardinal" || name == "single" || name == "longint" ||
            name == "longword" || name == "int32" || name == "uint32" || name == "longbool" || name == "dword")
            return 4;
        if (name == "int64" || name == "qword" || name == "uint64" || name == "double" ||
            name == "extended" || name == "cextended") return 8;
        if (name == "pointer" || name == "nativeint" || name == "nativeuint" || name == "ptrint" ||
            name == "ptruint" || name == "sizeint" || name == "sizeuint") return arch_info.ptr_size;
        undecided = true;
        return 0;
    }

    bool waits(const String& name) const { return unsettled && unsettled->contains(name); }

    Value primary(unsigned depth, bool live) {
        if (depth > 128) error(current, "conditional expression too deep");
        Token first = current;
        if (accept("not")) {
            auto value = primary(depth + 1, live);
            if (live && value.real) error(first, "expected integer or Boolean after 'not' in $IF");
            if (value.boolean()) return value.n == 0;
            return ~i64(value.n);
        }
        if (accept("-")) {
            auto value = primary(depth + 1, live);
            return value.real ? Value::fp(-*value.real) : Value(-value.n);
        }
        if (accept("(")) {
            auto value = expression(depth + 1, live);
            expect(")");
            return value;
        }
        if (accept("defined")) {
            usize start = tokens.size() - 1;
            expect("(");
            const String& name = identifier();
            bool defined = defines.contains(name);
            expect(")");
            if (waits(name)) {
                undecided |= live;
                return 0;
            }
            tokens.resize(start + 1);
            tokens.back().word = input.words.identifier(defined ? "true" : "false");
            return defined;
        }
        if (accept("declared")) {
            expect("(");
            const auto& name = identifier();
            expect(")");
            if (before_system) return 0;
            if (operands) return live && operands->declared(name);
            undecided |= live;
            return 0;
        }
        if (!saved && accept("sizeof")) {
            expect("(");
            const auto& name = identifier();
            if (current.text() == ")" && current.kind == TK::Symbol) {
                advance();
                return live ? size_of(name) : 0;
            }
            undecided |= live;
            while (current.kind != TK::End && current.text() != ")") advance();
            expect(")");
            return 0;
        }
        if (accept("true")) return 1;
        if (accept("false")) return 0;
        if (current.kind == TK::Integer) {
            // In directives a digit string can denote a positive QWord.
            // Explicit binary, octal and hex literals encode Int64 bits.
            u64 value = std::strtoull(first.text().c_str(), nullptr, 10);
            Value result = decimal ? Value(value) : Value(i64(value));
            advance();
            return result;
        }
        if (current.kind == TK::Real) {
            advance();
            auto d = x87_to_f64(real_literal(first.text()));
            if (!std::isfinite(d)) error(first, "real literal out of range");
            return Value::fp(d);
        }
        if (current.kind == TK::Id) {
            usize start = tokens.size();
            const auto& name = identifier();
            // Pascal constant or intrinsic such as High.
            auto operand = [&]() -> Value {
                for (int depth = 0; current.kind != TK::End && (depth || current.text() == "(" || current.text() == ".");) {
                    if (current.text() == ".") advance();
                    depth += (current.text() == "(") - (current.text() == ")");
                    advance();
                }
                undecided |= live && !operands;
                if (!operands || !live) return 0;
                Vec<Token> expression(tokens.begin() + start, tokens.end());
                expression.push_back(current);
                expression.back().kind = TK::End;
                return operands->value(std::move(expression));
            };
            auto it = waits(name) ? defines.end() : defines.find(name);
            if (it != defines.end() && it->second) {
                int value = *it->second;
                tokens.back().word = input.words.literal(std::to_string(value));
                tokens.back().kind = TK::Integer;
                return value;
            }
            if (live && it != defines.end())
                error(first, "conditional symbol '" + first.spelling() + "' has no numeric value, use Defined");
            return operand();
        }
        error(first, "expected operand in $IF");
    }

    static int precedence(const Token& t) {
        if (t.kind != TK::Id && t.kind != TK::Symbol) return 0;
        const auto& op = t.text();
        if (op == "=" || op == "<>" || op == "<" || op == ">" || op == "<=" || op == ">=" || op == "in") return 1;
        if (op == "+" || op == "-" || op == "or" || op == "xor") return 2;
        if (op == "*" || op == "/" || op == "div" || op == "mod" || op == "and" || op == "shl" || op == "shr")
            return 3;
        return 0;
    }

    static Value binary(const Token& token, Value a, Value b) {
        const auto& op = token.text();
        if (op == "and" || op == "or" || op == "xor") {
            if (a.boolean() && !b.boolean()) error(token, "expected Boolean after '" + op + "' in $IF");
            if (a.real || b.real) error(token, "expected integer operands for '" + op + "' in $IF");
            if (op == "and") return i64(a.n & b.n);
            if (op == "or") return i64(a.n | b.n);
            return i64(a.n ^ b.n);
        }
        if (precedence(token) == 1) {
            auto compare = [&](auto x, auto y) {
                if (op == "=") return x == y;
                if (op == "<>") return x != y;
                if (op == "<") return x < y;
                if (op == "<=") return x <= y;
                if (op == ">") return x > y;
                return x >= y;
            };
            return a.real || b.real ? compare(a.number(), b.number()) : compare(a.n, b.n);
        }
        if (op == "/" || a.real || b.real) {
            double x = a.number(), y = b.number();
            if (op == "+") return Value::fp(x + y);
            if (op == "-") return Value::fp(x - y);
            if (op == "*") return Value::fp(x * y);
            if (op == "/" && y == 0) error(token, "division by zero in $IF");
            if (op == "/") return Value::fp(x / y);
            error(token, "expected integer operands for '" + op + "' in $IF");
        }
        if (op == "+") return a.n + b.n;
        if (op == "-") return a.n - b.n;
        if (op == "*") {
            u64 product = u64(a.n) * u64(b.n);
            return (a.n < 0) != (b.n < 0) ? Value(i64(product)) : Value(product);
        }
        if (op == "shl" || op == "shr") {
            if (u64(b.n) >= 64) return 0;
            return i64(op == "shl" ? u64(a.n) << u64(b.n) : u64(a.n) >> u64(b.n));
        }
        if (!b.n) error(token, "division by zero in $IF");
        return op == "div" ? a.n / b.n : a.n % b.n;
    }

    Value membership(Value value, unsigned depth, bool live) {
        expect("[");
        if (live && value.real) error(current, "expected integer before 'in' in $IF");
        bool found = false;
        UnorderedSet<i64> members;
        if (!accept("]")) {
            do {
                Token start = current;
                Value item = primary(depth + 1, live);
                if (!live || undecided) continue;
                if (item.real) error(start, "expected integer set element in $IF");
                if (!members.insert(i64(item.n)).second) error(start, "duplicate set element in $IF");
                found |= item.n == value.n;
            } while (accept(","));
            expect("]");
        }
        return found;
    }

    Value expression(unsigned depth, bool live, int min = 1) {
        Value left = primary(depth, live);
        while (precedence(current) >= min) {
            Token op = current;
            advance();
            if (op.text() == "in") {
                left = membership(left, depth, live);
                continue;
            }
            // In a directive, 0 and 1 are Booleans too. A skipped operand
            // still has to parse, but it need not name an available symbol.
            bool skip = !live || undecided || (left.boolean() &&
                ((op.text() == "or" && left.n) || (op.text() == "and" && !left.n)));
            Value right = expression(depth, !skip, precedence(op) + 1);
            if (!skip && !undecided) left = binary(op, left, right);
        }
        return left;
    }

    bool evaluate() {
        read();
        auto value = expression(0, true);
        if (current.kind != TK::End) error(current, "unexpected text in $IF: " + current.text());
        if (!undecided && !value.boolean()) error(at, "expected Boolean result in $IF");
        tokens.push_back(current);
        return value.n != 0;
    }
};

// Distinguish control characters (^M) from pointer types and dereferences.
static bool control_character(const Input& input, const Vec<Token>& before) {
    char after = input.peek(2);
    if (input.peek() != '^' || before.empty() || letter(after) || digit(after)) return false;
    const Token& last = before.back();
    if (last.kind == TK::Id) return last.text() == "in" || last.text() == "case";
    const String& s = last.text();
    if (last.kind != TK::Symbol || s == ")" || s == "]" || s == "^" || s == "." || s == "@" || s == ":") return false;
    if (s != "=") return true;
    // In X = ^M, check for a type declaration. Ignore const inside parameter lists.
    int depth = 0;
    for (usize i = before.size(); i--;) {
        const String& word = before[i].text();
        if (before[i].kind == TK::Symbol) depth += word == ")" ? 1 : word == "(" ? -1 : 0;
        if (before[i].kind != TK::Id || depth > 0) continue;
        if (word == "type") return false;
        if (word == "const" || word == "begin") return true;
    }
    return false;
}

struct Branch {
    Token at;
    bool parent, taken, saw_else = false;
    bool expression = false; // opened by $IF
    bool deferred = false; // condition depends on declarations
    // Switch state at entry to a deferred conditional.
    Mode mode = {};
    Lexical lexical = {};
    usize saved = 0;
};

// Includes share scanner state with the containing unit.
struct State {
    Scanner& scanner;
    const String& unit;
    Scanned result;
    Vec<Token>& tokens = result.tokens;
    Defines defines;
    UnorderedSet<String> unsettled; // symbols that deferred conditionals can change
    Mode mode;
    Lexical lexical;
    // {$define name := text}. Expanded where the name occurs.
    StringMap<String> macros;
    unsigned expansions = 0;
    Vec<Mode> saved; // {$push} saves per-token switches only
    Vec<Branch> branches;
    bool active = true;

    void unicode_strings(bool enabled) {
        if (enabled) defines.try_emplace("unicode");
        else if (mode.unicode_strings) defines.erase("unicode");
        mode.unicode_strings = enabled;
    }

    void dialect(const Token& at, const String& name) {
        if (name != "delphi" && name != "delphiunicode" && name != "objfpc" && name != "fpc")
            error(at, "unsupported Pascal mode '" + name + "'");
        unicode_strings(name == "delphiunicode");
        mode.delphi = name == "delphi" || mode.unicode_strings;
        mode.prefixed_attributes = mode.delphi;
        mode.statement_expressions = mode.delphi;
        mode.type_inquiry = name == "objfpc";
        mode.implicit_result = name != "fpc";
        mode.type_helpers = mode.multi_helpers = mode.objective_c = false;
        mode.implicit_generics = mode.anonymous = mode.references = mode.array_operators = mode.delphi;
        mode.record_composition = false;
        mode.long_strings = mode.var_string_checks = mode.delphi;
        mode.pointer_math = !mode.delphi;
        mode.auto_deref = mode.duplicate_locals = mode.delphi;
        mode.pointer_to_procvar = mode.classic_procvars = mode.delphi;
        mode.nested_comments = mode.repeat_forward = !mode.delphi;
        mode.enum_size = mode.delphi ? 1 : 4;
        mode.pack_set = mode.delphi ? 1 : 0;
        mode.published = false;
        lexical.multiline = name != "fpc";
        defines.erase("fpc_delphi");
        defines.erase("fpc_objfpc");
        defines.erase("fpc_fpc");
        defines.try_emplace(mode.delphi ? "fpc_delphi" : "fpc_" + name);
    }

    State(Scanner& s, const Token& at, bool builtin) : scanner(s), unit(*at.file) {
        for (auto* name : {"fpc", "ftlpas", "endian_little", "fpc_little_endian", "conditionalexpressions"})
            defines.try_emplace(name);
        // Predefined feature symbols.
        for (auto* name : {"console", "cpuint64", "fpc_has_type_single", "fpc_has_type_double", "fpc_has_cextended",
                           "fpc_currency_is_int64", "fpc_comp_is_int64", "fpc_has_unicodestring", "fpc_has_cpstring",
                           "fpc_widestring_equal_unicodestring", "fpc_has_ansichar_char", "fpc_has_constref",
                           "fpc_has_operator_enumerator", "fpc_has_feature_support", "fpc_has_internal_abs_long",
                           "fpc_has_internal_abs_int64", "fpc_has_internal_bsf", "fpc_has_internal_bsr",
                           "fpc_has_internal_rox", "fpc_has_internal_sar", "fpc_has_membar", "fpc_has_resstrinits",
                           "fpc_has_winlikeresources", "fpc_dynarraycopy_fixed", "fpc_variantcopy_fixed",
                           "fpc_setbase_used", "fpc_rtti_packset1", "str_concat_procs"})
            defines.try_emplace(name);
        if (!target_is_x64) defines.try_emplace("fpc_requires_proper_alignment");
        auto numeric = [&](const char* name, int value) {
            define(at, name, true, value, std::to_string(value));
        };
        numeric("fpc_version", fpc_version);
        numeric("fpc_release", fpc_release);
        numeric("fpc_patch", fpc_patch);
        numeric("fpc_fullversion", fpc_version * 10000 + fpc_release * 100 + fpc_patch);
        String version = "ver" + std::to_string(fpc_version);
        defines.try_emplace(version);
        version += "_" + std::to_string(fpc_release);
        defines.try_emplace(version);
        defines.try_emplace(version + "_" + std::to_string(fpc_patch));
        defines.try_emplace(os());
        defines.try_emplace("cpu" + cpu());
        defines.try_emplace(arch_info.ptr_size == 8 ? "cpu64" : "cpu32");
        defines.try_emplace(target_is_x64 ? "cpuamd64" : "cpuarm64");
        if (arch_info.arch == Arch::X64) defines.try_emplace("fpusse64");
        if (arch_info.arch == Arch::A64) defines.try_emplace("fpuvfp");
        if (target_os_macos || target_os_linux) defines.try_emplace("unix");
        if (target_os_macos) defines.try_emplace("macosx");
        if (target_os_windows) {
            defines.try_emplace("mswindows");
            defines.try_emplace("windows");
        }
        // The embedded RTL has a fixed dialect and target ABI. A project can
        // undefine a CPU symbol to select portable code in its own sources.
        dialect(at, builtin ? "delphi" : fold(s.options.mode));
        if (builtin) return;
        mode.long_strings = s.options.long_strings;
        lexical.strict_utf8 = s.options.strict_utf8;
        for (const String& sym : s.options.defines) defines.try_emplace(fold(sym));
        for (const String& sym : s.options.undefines) define(at, fold(sym), false);
    }

    bool test(const Token& at, StringView cmd, StringView source, Branch& branch, Vec<Token>* tokens = nullptr) {
        if (source.empty()) error(at, "expected conditional expression");
        if (cmd == "ifopt") {
            String arg = fold(source);
            if (arg.size() == 2) {
                if (auto option = switch_flag(mode, StringView(arg).substr(0, 1)))
                    return *option == flag(at, StringView(arg).substr(1));
            }
            error(at, "unsupported $IFOPT switch '" + arg + "'");
        }
        Condition condition{at, defines, {scanner.words, at.file, source, 0, at.line, at.column, &lexical}};
        bool result = false;
        if (cmd == "ifdef" || cmd == "ifndef") {
            String name = fold(conditional_symbol(at, source));
            if (!unsettled.contains(name)) return defines.contains(name) == (cmd == "ifdef");
            // Keep the entire name as one token when replaying the condition.
            auto add = [&](TK kind, StringView text) {
                Token t = at;
                t.kind = kind;
                t.word = kind == TK::Id ? scanner.words.identifier(text) : scanner.words.literal(text);
                condition.tokens.push_back(t);
            };
            if (cmd == "ifndef") add(TK::Id, "not");
            add(TK::Id, "defined");
            add(TK::Symbol, "(");
            add(TK::Id, name);
            add(TK::Symbol, ")");
            condition.tokens.emplace_back();
            condition.undecided = true;
        } else {
            condition.unsettled = &unsettled;
            condition.before_system = header() == Header::BeforeSystem;
            result = condition.evaluate();
        }
        if (condition.undecided && !branch.deferred) {
            branch.deferred = true;
            branch.mode = mode;
            branch.lexical = lexical;
            branch.saved = saved.size();
        }
        if (tokens) *tokens = std::move(condition.tokens);
        return result;
    }

    bool waiting() const { return std::ranges::any_of(branches, &Branch::deferred); }

    Conditional& mark(Token at, Conditional::Part part, Vec<Token> condition = {}, StringView text = {}) {
        auto entry = std::make_unique<Conditional>();
        entry->part = part;
        entry->condition = std::move(condition);
        entry->spelling = String(text);
        entry->hash = Words::hash(entry->spelling) + part;
        at.kind = TK::Directive;
        at.word = entry.get();
        tokens.push_back(std::move(at));
        return *result.conditionals.emplace_back(std::move(entry));
    }
    // Emit diagnostics only for the selected branch.
    void fail(const Token& at, StringView message) {
        if (!waiting()) error(at, String(message));
        mark(at, Conditional::Failure, {}, message);
    }
    void warn(const Token& at, StringView message) {
        if (waiting()) mark(at, Conditional::Warning, {}, message);
        else warn_at(Warn::Cpp, at, String(message));
    }

    void define(const Token& at, const String& name, bool defined, Optional<int> value = {}, Optional<StringView> macro = {}) {
        if (waiting() || unsettled.contains(name)) {
            // Macro expansion runs before the parser selects a branch.
            if (lexical.macros && (macro || macros.contains(name)))
                fail(at, "a macro cannot depend on declarations");
            if (auto it = defines.find(name); unsettled.insert(name).second && it != defines.end()) result.symbols.insert(*it);
            mark(at, defined ? Conditional::Define : Conditional::Undefine, {}, name).value = value;
            return;
        }
        if (defined) defines[name] = value;
        else defines.erase(name);
        if (macro) macros[name] = String(*macro);
        else macros.erase(name);
    }

    // Each deferred branch must restore the switch state used to scan subsequent tokens.
    void leave(const Token& at, const Branch& b) {
        if (!b.deferred) return;
        if (mode.key() == b.mode.key() && lexical == b.lexical && saved.size() == b.saved) return;
        fail(at, "a compiler switch cannot stay changed after a conditional that depends on declarations");
        mode = b.mode;
        lexical = b.lexical;
        saved.resize(b.saved);
    }

    String include_path(const Token& at, const String& name) {
        String path = lookup(scanner, directory(*at.file), name);
        for (const String& dir : scanner.options.include_dirs) {
            if (!path.empty()) break;
            path = lookup(scanner, dir, name);
        }
        return path;
    }

    void resource(const Token& at, String name) {
        if (!fold(name).ends_with(".res"))
            error(at, "expected a compiled .res file in resource directive");
        bool wildcard = name.size() == 5 && name.front() == '*';
        if (wildcard) {
            String stem = unit.substr(unit.rfind('/') + 1);
            name = stem.substr(0, stem.rfind('.')) + name.substr(1);
        }
        String path = include_path(at, name);
        // Projects often omit the platform-specific default resource.
        if (path.empty() && wildcard) return;
        String body;
        auto* bytes = path.empty() ? nullptr : source_file(path, body);
        if (!bytes) return fail(at, "cannot read resource '" + name + "'");
        read_resources(waiting() ? mark(at, Conditional::Resources).resources : result.resources, at, path, *bytes);
    }

    bool timestamp(Token& at, StringView symbol) {
        static constexpr struct { StringView name; const char* format; } fields[] = {
            {"%date%", "%Y/%m/%d"}, {"%time%", "%H:%M:%S"},
            {"%dateyear%", "%Y"}, {"%datemonth%", "%m"}, {"%dateday%", "%d"},
            {"%timehour%", "%H"}, {"%timeminute%", "%M"}, {"%timesecond%", "%S"},
        };
        const char* format = nullptr;
        for (auto& field : fields)
            if (symbol == field.name) { format = field.format; break; }
        if (!format) return false;
        std::time_t when = scanner.build_time;
        std::tm parts;
        // The driver includes SOURCE_DATE_EPOCH in its command key.
        if (const char* epoch = std::getenv("SOURCE_DATE_EPOCH")) {
            const char* end = epoch + std::strlen(epoch);
            auto parsed = std::from_chars(epoch, end, when);
            if (parsed.ec != std::errc() || parsed.ptr != end || when < 0 || when > 253402300799LL)
                error(at, "SOURCE_DATE_EPOCH must be an integer between 0 and 253402300799");
            gmtime_r(&when, &parts);
        } else {
            Track::uncacheable("%DATE% / %TIME%");
            localtime_r(&when, &parts);
        }
        char buf[16];
        std::strftime(buf, sizeof buf, format, &parts);
        // Individual fields expand to decimal integers. DATE and TIME expand to text.
        bool numeric = symbol != "%date%" && symbol != "%time%";
        if (numeric) at.kind = TK::Integer;
        at.word = scanner.words.literal(numeric && buf[0] == '0' ? buf + 1 : buf);
        return true;
    }

    void include(Token at, const String& name, unsigned depth) {
        if (name.empty()) error(at, "expected include filename");
        if (name.front() == '%' && name.back() == '%') {
            String symbol = fold(name);
            at.kind = TK::Text;
            if (symbol == "%fpctargetcpu%" || symbol == "%fpctarget%") at.word = scanner.words.literal(cpu());
            else if (symbol == "%fpctargetos%") at.word = scanner.words.literal(target_os_macos ? "Darwin" : "Linux");
            else if (symbol == "%fpcversion%")
                at.word = scanner.words.literal(std::to_string(fpc_version) + "." + std::to_string(fpc_release) +
                                                "." + std::to_string(fpc_patch));
            else if (symbol == "%currentroutine%") {
                at.kind = TK::RoutineName;
                at.word = scanner.words.literal(symbol);
            } else if (symbol == "%file%")
                at.word = scanner.words.literal(StringView(*at.file).substr(at.file->rfind('/') + 1));
            else if (symbol == "%line%") at.word = scanner.words.literal(std::to_string(at.line));
            else if (!timestamp(at, symbol)) {
                String key = symbol.substr(1, symbol.size() - 2);
                for (char& ch : key)
                    if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
                StringView value = Track::env_value(key);
                if (Track::on()) Track::add(Track::Env, key, hash128(value).hex());
                if (value.empty()) warn(at, "environment variable '" + key + "' is empty or undefined");
                at.word = scanner.words.literal(value);
            }
            tokens.push_back(std::move(at));
            return;
        }
        if (depth >= 64) error(at, "include nesting exceeds 64 files");
        String path = include_path(at, name);
        String body;
        auto* bytes = path.empty() ? nullptr : source_file(path, body);
        if (!bytes) return fail(at, "cannot read include '" + name + "'");
        file(arena().make<String>(path), *bytes, depth + 1);
    }

    // FPC loads System after the program heading or the unit's interface keyword.
    // Until then Declared is false even for builtins.
    enum class Header { BeforeSystem, AfterSystem, End };
    Header header() const {
        if (tokens.empty()) return Header::BeforeSystem;
        const String& kind = tokens.front().text();
        if (kind != "program" && kind != "unit" && kind != "library") return Header::End;
        for (usize i = 0; i < tokens.size(); ++i) {
            if (tokens[i].text() != ";") continue;
            if (kind == "unit") {
                if (++i == tokens.size()) return Header::BeforeSystem;
                if (tokens[i].text() != "interface") return Header::End;
            }
            return i + 1 == tokens.size() ? Header::AfterSystem : Header::End;
        }
        return Header::BeforeSystem;
    }
    bool module_header() const { return header() != Header::End; }

    // Accepted for compatibility. These settings have no effect.
    static bool ignored(StringView cmd) {
        static const UnorderedSet<StringView> names = {
            "apptype", "imagebase", "asmmode", "setpeflags", "setpeosversion",
            "setpeuserversion", "setpesubsysversion", "optimization",
            "warn", "warnings", "notes", "hints", "note", "hint", "o", "d", "debuginfo", "l", "localsymbols", "y",
            "referenceinfo", "definitioninfo", "region", "endregion", "description", "copyright", "version",
            "screenname", "appid", "appname", "threadname", "smartlink", "s", "stackchecking",
            "p", "openstrings", "f", "farcalls", "g", "importeddata", "k", "n", "e", "u", "floatingpointemulation",
            "fputype", "mmx", "saturation", "maxfpuregisters", "minfpconstprec", "profile", "pic",
            "externalsym", "nodefine", "hppemit", "weakpackageunit", "denypackageunit", "libexport",
            "memory", "maxstacksize", "minstacksize", "objectchecks", "implicitexceptions", "ieeeerrors",
            "safefpuexceptions", "checkfpuexceptions", "wait", "asmcpu", "varparacopyoutcheck", "stringchecks",
            "checkcasecoverage", "librarypath", "objectpath", "frameworkpath",
        };
        return names.contains(cmd);
    }

    // "{$R+,Q-}" sets several one-letter switches.
    bool switches(Token at, StringView raw, unsigned prefix, unsigned depth) {
        if (raw.size() < 5 || !letter(raw[0]) || (raw[1] != '+' && raw[1] != '-') || trim(raw.substr(2)).substr(0, 1) != ",")
            return false;
        while (!raw.empty()) {
            usize n = raw.find(',');
            StringView part = trim(raw.substr(0, n));
            if (part.size() != 2) error(at, "expected a switch in compiler directive");
            directive(at, part, prefix, depth);
            raw = n == StringView::npos ? StringView() : raw.substr(n + 1);
        }
        return true;
    }

    void line_ending(const Token& at, const String& arg) {
        if (arg == "cr") lexical.newline = "\r";
        else if (arg == "crlf") lexical.newline = "\r\n";
        else if (arg == "lf") lexical.newline = "\n";
        else if (arg == "platform" || arg == "native") lexical.newline = target_os_windows ? "\r\n" : "\n";
        else if (arg == "source") lexical.newline = {};
        else error(at, "unknown line ending '" + arg + "'");
    }

    void rtti(const Token& at, Token first, StringView value) {
        Input input{scanner.words, at.file, value, 0, first.line, first.column};
        Token next;
        auto read = [&] {
            while (!input.done() && space(input.peek())) input.take();
            next = input.here(mode);
            if (!input.done()) input.token(next);
        };
        auto accept = [&](StringView word) {
            if (next.text() != word) return false;
            read();
            return true;
        };
        auto expect = [&](StringView word) {
            if (!accept(word)) error(next.kind == TK::End ? at : next, "expected '" + String(word) + "' in $RTTI");
        };
        read();
        mode.inherit_rtti = accept("inherit");
        if (!mode.inherit_rtti) expect("explicit");
        mode.rtti = 0;
        bool options = false;
        while (next.text() == "methods" || next.text() == "properties" || next.text() == "fields") {
            options = true;
            String group = next.text();
            read();
            expect("(");
            bool list = accept("[");
            unsigned mask = 0;
            do {
                if (list && next.text() == "]") break;
                if (list && accept("vcprivate")) mask |= 1;
                else if (list && accept("vcprotected")) mask |= 2;
                else if (list && accept("vcpublic")) mask |= 4;
                else if (list && accept("vcpublished")) mask |= 8;
                else if (!list && accept("defaultfieldrttivisibility")) mask |= 15;
                else if (!list && (accept("defaultpropertyrttivisibility") || accept("defaultmethodrttivisibility"))) mask |= 12;
                else error(next, "expected a visibility class in $RTTI");
            } while (accept(","));
            if (list) expect("]");
            expect(")");
            if (group == "fields") mode.rtti |= mask;
            if (group == "properties") mode.rtti |= mask << 4;
        }
        if (!options && !mode.inherit_rtti) error(at, "$RTTI EXPLICIT requires a member selection");
        if (next.kind != TK::End) error(next, "unexpected text in $RTTI");
    }

    void message(const Token& at, StringView value) {
        usize n = 0;
        while (n < value.size() && letter(value[n])) ++n;
        String level = fold(value.substr(0, n));
        StringView text = trim(value.substr(n));
        if (text.size() > 1 && text.front() == '\'' && text.back() == '\'') text = text.substr(1, text.size() - 2);
        if (level == "error" || level == "fatal") return fail(at, text);
        if (level == "warn" || level == "warning") warn(at, text);
        else if (!level.empty() && level != "hint" && level != "note" && level != "info")
            error(at, "unknown message level '" + level + "'");
    }

    // The replacement can redefine or undefine itself while it is being scanned.
    void expand(const Token& at, String text, unsigned depth) {
        if (++expansions > 64) error(at, "macro '" + at.spelling() + "' expands without end");
        usize first = tokens.size();
        file(at.file, text, depth + 1);
        for (usize i = first; i < tokens.size(); ++i) {
            tokens[i].file = at.file;
            tokens[i].line = at.line;
            tokens[i].column = at.column;
        }
        --expansions;
    }

    void directive(Token at, StringView body, unsigned prefix, unsigned depth) {
        StringView raw = trim(body);
        if (raw.empty()) error(at, "expected compiler directive after '$'");
        if (raw.find('\0') != StringView::npos) error(at, "NUL in compiler directive");
        usize n = 0;
        while (n < raw.size() && !space(raw[n]) && raw[n] != '(' && raw[n] != '+' && raw[n] != '-') ++n;
        if (active && switches(at, raw, prefix, depth)) return;
        String cmd = fold(raw.substr(0, n));
        StringView value = trim(raw.substr(n));
        String arg = fold(value);
        auto argument = [&] {
            Input start{scanner.words, at.file, body.substr(0, value.data() - body.data()), 0,
                        at.line, at.column + prefix};
            while (!start.done()) start.take();
            return start.here(mode);
        };
        if (cmd == "if" || cmd == "ifdef" || cmd == "ifndef" || cmd == "ifopt") {
            Branch branch{at, active, false, false, cmd == "if"};
            Vec<Token> condition;
            active = active && test(argument(), cmd, value, branch, &condition);
            if (branch.deferred) mark(at, Conditional::If, std::move(condition));
            active |= branch.deferred;
            branch.taken = active;
            branches.push_back(std::move(branch));
        } else if (cmd == "else" || cmd == "elseif") {
            if (branches.empty()) error(at, "unmatched $" + cmd);
            auto& b = branches.back();
            if (b.saw_else) error(at, "unexpected $" + cmd + " after $ELSE");
            b.saw_else = cmd == "else";
            leave(at, b);
            bool waiting = b.deferred;
            if (!b.parent || (b.taken && !waiting)) {
                active = false;
                return;
            }
            Vec<Token> condition;
            active = b.saw_else || test(argument(), cmd, value, b, &condition);
            if (b.deferred) {
                mark(at, b.saw_else ? Conditional::Else : waiting ? Conditional::ElseIf : Conditional::If, std::move(condition));
                active = true;
            }
            b.taken |= active;
        } else if (cmd == "endif" || cmd == "ifend") {
            if (branches.empty()) error(at, "unmatched $" + cmd);
            leave(at, branches.back());
            Branch b = take_back(branches);
            if (lexical.legacy_ifend && b.expression != (cmd == "ifend"))
                error(at, b.expression ? "expected $IFEND to close $IF" : "expected $ENDIF", &b.at, "opened here");
            active = b.parent;
            if (b.deferred) mark(at, Conditional::End);
        } else if (!active) return;
        else if (cmd == "define" || cmd == "undef") {
            String name = fold(conditional_symbol(at, value));
            StringView rest = trim(value.substr(name.size()));
            if (cmd == "define" && rest.starts_with(":=")) {
                StringView text = trim(rest.substr(2));
                int number = 0;
                auto [end, failed] = std::from_chars(text.data(), text.data() + text.size(), number);
                bool whole = failed == std::errc() && end == text.data() + text.size();
                return define(at, name, true, whole ? Optional<int>(number) : Optional<int>(), text);
            }
            define(at, name, cmd == "define");
        } else if (cmd == "include" || (cmd == "i" && arg != "+" && arg != "-")) {
            include(at, path_argument(at, value), depth);
        } else if (cmd == "linklib" || cmd == "linkframework") {
            String name = path_argument(at, value);
            bool framework = cmd == "linkframework";
            if (name.empty()) fail(at, "expected library name");
            else if (framework && !target_os_macos) fail(at, "$LINKFRAMEWORK requires a macOS target");
            // Keep link order when an earlier conditional still needs type information.
            else if (!result.conditionals.empty()) mark(at, framework ? Conditional::LinkFramework : Conditional::LinkLib, {}, name);
            else result.libraries.push_back({std::move(name), framework});
        } else if (cmd == "unitpath") {
            String path = path_argument(at, value);
            if (path.empty()) error(at, "expected directory in $UNITPATH");
            result.unit_dirs.push_back(join(directory(*at.file), path));
        } else if (cmd == "fatal" || cmd == "error" || cmd == "stop") fail(at, value);
        else if (cmd == "warning") warn(at, value);
        else if (cmd == "info") {
            if (Quiet::discard) throw Error{};
            if (scanner.options.verbose)
                std::fprintf(stderr, "%s:%u:%u: %s\n", at.file->c_str(), at.line, at.column, String(value).c_str());
        } else if (cmd == "mode") {
            // Mode changes reset most switches and define conditional symbols.
            if (waiting()) fail(at, "a mode cannot depend on declarations");
            else dialect(at, arg);
        }
        else if (cmd == "message") message(at, value);
        else if (cmd == "macro") lexical.macros = flag(at, arg);
        else if (cmd == "legacyifend") lexical.legacy_ifend = flag(at, arg);
        else if (cmd == "rtti") rtti(at, argument(), value);
        else if (cmd == "codealign") {
            usize n = arg.find('=');
            unsigned bytes = 0;
            for (char c : StringView(arg).substr(n == String::npos ? 0 : n + 1)) {
                if (!digit(c) || bytes > 65536) error(at, "invalid code alignment");
                bytes = bytes * 10 + (c - '0');
            }
            if (bytes & (bytes - 1)) error(at, "code alignment must be a power of two");
        }
        else if (cmd == "goto") lexical.goto_labels = flag(at, arg);
        else if (cmd == "textblock" || cmd == "multilinestringlineending") line_ending(at, arg);
        else if (cmd == "multilinestringtrimleft") {
            lexical.trim_auto = arg == "auto";
            lexical.trim = arg == "all" ? Lexical::trim_all : 0;
            if (!arg.empty() && digit(arg[0]) &&
                std::from_chars(arg.data(), arg.data() + arg.size(), lexical.trim).ec != std::errc())
                error(at, "indentation to remove exceeds 65535");
        } else if (cmd == "m" && arg != "+" && arg != "-") return; // stack and heap sizes
        else if (cmd == "zerobasedstrings" || cmd == "bitpacking" || cmd == "checkpointer") {
            if (flag(at, arg)) error(at, "unsupported compiler directive $" + String(raw));
        } else if (cmd == "push") saved.push_back(mode);
        else if (cmd == "pop") {
            if (saved.empty()) error(at, "$POP without $PUSH");
            // UnicodeStrings applies to the whole module, including after $POP.
            saved.back().unicode_strings = mode.unicode_strings;
            mode = take_back(saved);
        } else if (cmd == "interfaces") {
            if (arg != "com" && arg != "corba" && arg != "default") error(at, "expected COM, CORBA or DEFAULT interfaces");
            mode.raw_interfaces = arg == "corba";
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
        } else if (cmd == "resource" || (cmd == "r" && arg != "+" && arg != "-")) {
            resource(at, path_argument(at, value));
        } else if (cmd == "inline" && arg == "auto") mode.inlining = true;
        else if ((cmd == "x" || cmd == "extendedsyntax") && !module_header())
            warn_at(Warn::Cpp, at, "extended syntax is a module switch and must precede declarations");
        else if (switch_flag(mode, cmd, &at, arg)) return;
        else if (cmd == "codepage") {
            if (arg != "utf8" && arg != "utf-8" && arg != "65001") error(at, "only UTF-8 source is supported");
            lexical.strict_utf8 = true;
        } else if (cmd == "modeswitch") {
            bool enabled = !arg.ends_with('-');
            if (!enabled || arg.ends_with('+')) arg.pop_back();
            if (arg == "typeinquiry") mode.type_inquiry = enabled;
            else if (arg == "result") {
                if (module_header()) mode.implicit_result = enabled;
                else warn_at(Warn::Cpp, at, "the result mode switch must precede declarations");
            }
            else if (arg == "objectivec1") mode.objective_c = enabled;
            else if (arg == "prefixedattributes") mode.prefixed_attributes = enabled;
            else if (arg == "typehelpers") mode.type_helpers = enabled;
            else if (arg == "multihelpers") mode.multi_helpers = enabled;
            else if (arg == "anonymousfunctions") mode.anonymous = enabled;
            else if (arg == "functionreferences") mode.references = enabled;
            else if (arg == "arrayoperators") mode.array_operators = enabled;
            else if (arg == "nestedprocvars") mode.nested_procvars = enabled;
            else if (arg == "implicitfunctionspecialization") mode.implicit_generics = enabled;
            else if (arg == "autoderef") mode.auto_deref = enabled;
            else if (arg == "ansistrings") mode.long_strings = enabled;
            else if (arg == "nestedcomments") mode.nested_comments = enabled;
            else if (arg == "duplicatelocals") mode.duplicate_locals = enabled;
            else if (arg == "repeatforward") mode.repeat_forward = enabled;
            else if (arg == "pointertoprocvar") mode.pointer_to_procvar = enabled;
            else if (arg == "classicprocvars") mode.classic_procvars = enabled;
            else if (arg == "pointermath")
                warn_at(Warn::Cpp, at, "unknown mode switch 'pointermath', use the {$POINTERMATH ON} directive");
            else if (arg == "statementexpressions") mode.statement_expressions = enabled;
            else if (arg == "recordcomposition") mode.record_composition = enabled;
            else if (arg == "multilinestrings") lexical.multiline = enabled;
            // The parser supports these extensions in all dialects.
            else if (enabled && (arg == "out" || arg == "exceptions" ||
                     arg == "allowinline" || arg == "class" ||
                     arg == "defaultparameters" || arg == "hintdirective" || arg == "initfinal" ||
                     arg == "objpas" || arg == "pchartostring" || arg == "properties")) return;
            else if (arg == "unicodestrings") {
                if (module_header()) unicode_strings(enabled);
                else warn_at(Warn::Cpp, at, "the UnicodeStrings mode switch must precede declarations");
            }
            else if (!enabled && arg == "macprocvars") return;
            else if (arg != "advancedrecords")
                error(at, "unsupported mode switch '" + arg + "'");
        } else if (cmd == "l" && arg != "+" && arg != "-") error(at, "cannot link the object file '" + String(value) + "'");
        else if (!ignored(cmd)) error(at, "unsupported compiler directive $" + String(raw));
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
                    if (is_directive) directive(at, input.source.substr(start, input.pos - start - 1), 2, depth);
                    return;
                }
            } else if (c == '*' && !brace && input.peek() == ')') {
                input.take();
                if (--level == 0) {
                    if (is_directive) directive(at, input.source.substr(start, input.pos - start - 2), 3, depth);
                    return;
                }
            } else if ((is_directive || mode.nested_comments) && (brace ? c == '{' : c == '(' && input.peek() == '*')) {
                if (!brace) input.take();
                ++level;
            }
        }
        error(at, is_directive ? "unterminated compiler directive" : "unterminated Pascal comment");
    }

    void file(const String* path, StringView source, unsigned depth) {
        Input input{scanner.words, path, source};
        input.lexical = &lexical;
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
                input.take();
                if (c == '\'') {
                    while (!input.done() && input.peek() != '\n' && input.peek() != '\r')
                        if (input.take() == '\'') break;
                }
            } else {
                if (c == '^' && control_character(input, tokens)) input.text(tok);
                else input.token(tok);
                if (lexical.macros && tok.kind == TK::Id && !macros.empty())
                    if (auto it = macros.find(tok.text()); it != macros.end()) {
                        expand(tok, it->second, depth);
                        continue;
                    }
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

Optional<bool> evaluate(const Token& at, const Vec<Token>& condition, const Defines& symbols, ConditionOperands* operands) {
    static Words words;
    scan_impl::Condition again{at, symbols, {words, at.file, {}}};
    again.operands = operands;
    again.saved = &condition;
    bool value = again.evaluate();
    return again.undecided ? Optional<bool>() : value;
}

String Scanner::find_unit(const String& name, const String& from, const Vec<String>& unit_dirs, const String& explicit_path) {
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
    for (const String& dir : unit_dirs) {
        result = find_in(dir);
        if (!result.empty()) return result;
    }
    for (const String& dir : options.unit_dirs) {
        result = find_in(dir);
        if (!result.empty()) return result;
    }
    return {};
}

Scanned Scanner::scan(const String& path, StringView builtin) {
    String storage;
    StringView source = builtin;
    if (builtin.empty()) {
        auto* bytes = scan_impl::source_file(path, storage);
        if (!bytes && Quiet::discard) throw Error{};
        if (!bytes) fatal_printf("cannot read Pascal file '%s'", path.c_str());
        source = *bytes;
    }
    Token start;
    start.file = &path;
    start.line = start.column = 1;
    scan_impl::State state(*this, start, !builtin.empty());
    state.file(arena().make<String>(path), source, 0);
    return std::move(state.result);
}

} // namespace Ftl::Pascal
