#include <charconv>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <setjmp.h>
#include <sys/stat.h>

template<class B> jmp_buf& ps_jump_context(B& b) {
    static_assert(sizeof(B) >= sizeof(jmp_buf) && alignof(B) >= alignof(jmp_buf));
    return *reinterpret_cast<jmp_buf*>(&b);
}

#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern int ps_argc, ps_exitcode, ps_finish_count;
extern char** ps_argv;
extern void (**ps_finish)();
extern void* ps_exitproc;
extern struct PsLateClass* ps_late_class;
#else
int ps_argc, ps_exitcode, ps_finish_count;
char** ps_argv;
void (**ps_finish)();
void* ps_exitproc;
struct PsLateClass* ps_late_class;
#endif
// Register late specializations' class constructors and destructors with the generic's unit.
struct PsLateClass {
    void (*run)();
    uint64_t unit;
    bool finish;
    PsLateClass *next, *after = nullptr;
    PsLateClass(void (*f)(), uint64_t owner, bool end)
        : run(f), unit(owner), finish(end), next(ps_late_class) {
        if (next) next->after = this;
        ps_late_class = this;
    }
};
// Run constructors in registration order and destructors in reverse.
PS_RTL void ps_run_late_classes(uint64_t unit, bool finish) {
    auto* p = ps_late_class;
    if (!finish) while (p && p->next) p = p->next;
    for (; p; p = finish ? p->next : p->after)
        if (p->unit == unit && p->finish == finish) p->run();
}
void ps_finish_stdio();
// Pop each finalizer before calling it so a nested Halt resumes with the next unit.
PS_RTL void ps_shutdown() {
    while (void* p = ps_exitproc) {
        ps_exitproc = nullptr;
        ((void(*)())p)();
    }
    while (ps_finish_count) ps_finish[--ps_finish_count]();
    ps_finish_stdio();
}
[[noreturn]] PS_RTL void ps_halt(int code) {
    ps_exitcode = code;
    ps_shutdown();
    exit(ps_exitcode);
}
[[noreturn]] PS_RTL void ps_run_error(int code) {
    fflush(stdout);
    fprintf(stderr, "Runtime error %d at $%016llX\n", code, (unsigned long long)(uintptr_t)__builtin_return_address(0));
    ps_halt(code);
}
PS_RTL PsStr ps_param(int i) { return i >= 0 && i < ps_argc ? PsStr(ps_argv[i]) : PsStr(); }
[[noreturn]] void ps_assertion_failed(const PsStr& message);
[[noreturn]] void ps_io_failed(int status, const PsStr& message);

// The common TTypeInfo header. The template argument is an identity in
// the Pascal type table, so distinct types sharing a C++ type stay distinct.
struct PsEnumName { int64_t value; const char* name; };
template<class T> PsOpen<T> ps_slice(PsOpen<T> a, intptr_t count, bool check) {
    if (check && (count < 0 || count > a.size())) ps_range_error();
    return PsOpen<T>(a.data(), count);
}

struct PsCritical {
    std::recursive_mutex* lock;
    void init() { lock = new std::recursive_mutex(); }
    void done() { delete lock; lock = nullptr; }
};
template<class T> T ps_exchange(T& cell, T value) { return __atomic_exchange_n(&cell, value, __ATOMIC_SEQ_CST); }
template<class T> T ps_exchange_add(T& cell, T value) { return __atomic_fetch_add(&cell, value, __ATOMIC_SEQ_CST); }
inline void ps_memory_barrier() { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
template<class T> T ps_compare_exchange(T& cell, T value, T expected) {
    __atomic_compare_exchange_n(&cell, &expected, value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return expected;
}

// A packed member keeps Unaligned usable on both sides of an assignment.
#pragma pack(push,1)
template<class T> struct PsUnaligned { T value; };
#pragma pack(pop)

// Pascal's untyped formal arguments denote storage, including unaligned
// fields. Never read the first element just to compute the address.
template<class T> const void* ps_const_address(const T& x) { return &x; }
PS_RTL void ps_move(const void* src, void* dst, intptr_t count) {
    if (count > 0) memmove(ps_nonnull(dst), ps_nonnull(src), size_t(count));
}
PS_RTL void ps_fill(void* dst, intptr_t count, int byte) {
    if (count > 0) memset(ps_nonnull(dst), byte, size_t(count));
}
template<class T> void ps_fill_words(void* dst, intptr_t count, T value) {
    ps_nonnull(dst, count > 0);
    for (intptr_t i = 0; i < count; ++i) memcpy((char*)dst + sizeof(T)*i, &value, sizeof(T));
}
template<class T> T ps_load_word(const void* src, intptr_t i) {
    T value;
    memcpy(&value, (const char*)src + sizeof(T)*i, sizeof(T));
    return value;
}
template<class T> intptr_t ps_index(const void* src, intptr_t count, T value) {
    ps_nonnull(src, count != 0);
    if constexpr (sizeof(T) == 1) {
        if (count > 0) {
            const void* hit = memchr(src, value, size_t(count));
            return hit ? (const char*)hit - (const char*)src : -1;
        }
    }
    // A negative count asks FPC to search up to a known sentinel.
    if (count < 0) count = INTPTR_MAX;
    for (intptr_t i = 0; i < count; ++i)
        if (ps_load_word<T>(src, i) == value) return i;
    return -1;
}
template<class T> intptr_t ps_compare_words(const void* a, const void* b, intptr_t count) {
    ps_nonnull(a, count > 0);
    ps_nonnull(b, count > 0);
    for (intptr_t i = 0; i < count; ++i) {
        T x = ps_load_word<T>(a, i), y = ps_load_word<T>(b, i);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}
PS_RTL intptr_t ps_compare_byte(const void* a, const void* b, intptr_t count) {
    int result = count > 0 ? memcmp(ps_nonnull(a), ps_nonnull(b), size_t(count)) : 0;
    return (result > 0) - (result < 0);
}
PS_RTL int64_t ps_free_mem(void* p, intptr_t size = 0) { ps_dealloc(p); return 0; }
template<class T> T* ps_realloc(T*& p, intptr_t bytes) {
    if (bytes <= 0) { ps_dealloc(p); p = nullptr; }
    else {
        void* q = ps_reallocate(p, size_t(bytes));
        if (!q) throw std::bad_alloc();
        p = (T*)q;
    }
    return p;
}
template<class T> T ps_abs(T v) { return v < 0 ? -v : v; }
template<class T> void ps_step(T& v, __int128 delta, __int128 low, __int128 high) {
    v = ps_checked_cast<T>(ps_ordinal(v) + delta, low, high);
}
template<class T> T ps_upcase(T v) { return v >= 'a' && v <= 'z' ? T(v - 32) : v; }
template<class C> intptr_t ps_strlen(const C* p) {
    intptr_t n = 0;
    if (p) while (p[n]) ++n;
    return n;
}
template<class C> PsText<C> ps_repeat(C ch, intptr_t n) {
    PsText<C> s;
    if (n > 0) {
        s.resize(n);
        for (intptr_t i = 0; i < n; ++i) s.data()[i] = ch;
    }
    return s;
}
template<class T, class C> void ps_set_transcoded(T& dst, const C* ptr, intptr_t count) {
    dst = T(PsText<C>(ptr, count < 0 ? 0 : count));
}

#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern thread_local uint16_t ps_ioerror;
#else
thread_local uint16_t ps_ioerror;
#endif
PS_RTL uint16_t ps_ioresult() { int n = ps_ioerror; ps_ioerror = 0; return uint16_t(n); }
PS_RTL void ps_io_fail(int code, bool check) {
    if (check) {
        const char* msg = code == 2 ? "File not found" : code == 5 ? "Access denied"
            : code == 102 ? "File not assigned" : code == 103 ? "File not open"
            : code == 104 ? "File not open for input"
            : code == 105 ? "File not open for output" : code == 106 ? "Invalid numeric input"
            : code == 100 ? "File read error" : "File write error";
        ps_io_failed(code, PsStr(msg));
    }
    if (!ps_ioerror) ps_ioerror = code;
}
// An unchecked I/O error suspends later operations until IOResult is
// consumed. A checked operation reports and clears that pending status.
PS_RTL bool ps_io_pending(bool check) {
    if (!ps_ioerror) return false;
    if (check) ps_io_fail(ps_ioresult(), true);
    return true;
}
PS_RTL void ps_io_check() { ps_io_pending(true); }

// The layout is shared with System.TextRec. A device callback updates the
// buffer cursors directly and reports errors through System.InOutRes.
enum { ps_fm_closed = 0xd7b0, ps_fm_input, ps_fm_output, ps_fm_inout, ps_fm_append };
struct PsFile {
    using Driver = void(*)(PsFile&);
    int fd = 0, mode = 0;
    int64_t size = 0, reserved = 0, pos = 0, end = 0;
    char* buf = nullptr;
    Driver open_fn = nullptr, io_fn = nullptr, flush_fn = nullptr, close_fn = nullptr;
    unsigned char user[32]{};
    char16_t name[256]{};
    PsShort<3> line_end{};
    char buffer[256]{};
    uint16_t codepage = 0;
    PsWide full_name;
    Driver read_wide = nullptr;
    void (*write_wide)(PsFile&, bool) = nullptr;
    unsigned char rest[4]{};

    void setup();
    PsFile() = default;
    explicit PsFile(int handle);
};
static_assert(sizeof(PsFile) == 920);

// FileRec and TextRec share the same inline name buffer. Longer paths
// retain the full name in a managed string.
template<class F> void ps_set_path(F& file, const PsStr& path) {
    PsWide wide(path);
    intptr_t n = wide.size() < 255 ? wide.size() : 255;
    if (n) memcpy(file.name, wide.data(), n * sizeof(char16_t));
    file.name[n] = 0;
    file.full_name = wide.size() > n ? std::move(wide) : PsWide();
}
template<class F> PsStr ps_file_path(const F& file) {
    if (file.full_name.ptr) return PsStr(file.full_name);
    intptr_t n = 0;
    while (n < 256 && file.name[n]) ++n;
    return PsStr(PsWide(file.name, n));
}

PS_LOCAL void ps_fill_text(PsFile& file) {
    file.pos = 0;
    do file.end = read(file.fd, file.buf, file.size); while (file.end < 0 && errno == EINTR);
    if (file.end < 0) { file.end = 0; ps_ioerror = 100; }
}
PS_LOCAL void ps_drain_text(PsFile& file) {
    intptr_t n = file.pos;
    file.pos = 0;
    for (intptr_t sent = 0; sent < n;) {
        auto done = write(file.fd, file.buf + sent, n - sent);
        if (done > 0) sent += done;
        else if (done == 0 || errno != EINTR) { ps_ioerror = 101; break; }
    }
}
PS_LOCAL void ps_close_text(PsFile& file) {
    // Only unnamed streams borrow a standard descriptor. A named file can
    // also get fd 0, 1 or 2 when a standard stream was closed.
    if (file.name[0] && close(file.fd)) ps_ioerror = 101;
    file.fd = -1;
}
PS_LOCAL void ps_text_device(PsFile& file) {
    bool output = file.mode != ps_fm_input;
    file.io_fn = output ? ps_drain_text : ps_fill_text;
    // A pipe or socket peer can be waiting for a prompt before it writes.
    struct stat st;
    bool device = output && fstat(file.fd,&st) == 0 &&
                  (S_ISCHR(st.st_mode) || S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode));
    file.flush_fn = device ? ps_drain_text : nullptr;
    file.close_fn = ps_close_text;
}
PS_LOCAL void ps_open_text(PsFile& file) {
    bool input = file.mode == ps_fm_input;
    int flags = input ? O_RDONLY : file.mode == ps_fm_append ? O_WRONLY | O_APPEND : O_WRONLY | O_CREAT | O_TRUNC;
    file.fd = file.name[0] ? open(ps_file_path(file).data(), flags, 0666) : input ? 0 : 1;
    if (file.fd < 0) { ps_ioerror = errno == ENOENT ? 2 : 5; return; }
    if (!input) file.mode = ps_fm_output;
    ps_text_device(file);
}
inline void PsFile::setup() {
    buf = buffer;
    size = sizeof buffer;
    line_end = PsShort<3>('\n');
    open_fn = ps_open_text;
}
inline PsFile::PsFile(int handle) {
    setup();
    codepage = ps_default_codepage;
    fd = handle;
    mode = fd ? ps_fm_output : ps_fm_input;
    ps_text_device(*this);
}
extern PsFile ps_input, ps_output, ps_erroutput, ps_stdout, ps_stderr;
PS_RTL void ps_assign(PsFile& file, const PsStr& path) {
    file = PsFile{};
    file.setup();
    file.mode = ps_fm_closed;
    file.fd = -1;
    ps_set_path(file, path);
}
PS_RTL void ps_set_text_buf(PsFile& file, void* buf, int64_t size) {
    file.buf = (char*)ps_nonnull(buf, size > 0);
    file.size = size;
    file.pos = file.end = 0;
}
PS_RTL bool ps_text_ready(PsFile& file, bool output, bool check) {
    if (ps_io_pending(check)) return false;
    if (file.mode == (output ? ps_fm_output : ps_fm_input)) return true;
    if (file.mode == ps_fm_input || file.mode == ps_fm_output) ps_io_fail(output ? 105 : 104, check);
    else ps_io_fail(103, check);
    return false;
}
PS_RTL void ps_close(PsFile& file, bool check) {
    if (ps_io_pending(check)) return;
    if (file.mode == 0 || file.mode == ps_fm_closed) { ps_io_fail(103, check); return; }
    if (file.mode == ps_fm_output && file.io_fn) file.io_fn(file);
    if (file.close_fn) file.close_fn(file);
    file.mode = ps_fm_closed;
    if (check) ps_io_check();
}
PS_RTL void ps_open(PsFile& file, int mode, bool check) {
    if (ps_io_pending(check)) return;
    if (!file.open_fn) { ps_io_fail(102, check); return; }
    if (file.mode != ps_fm_closed) ps_close(file, check);
    if (ps_ioerror) return;
    file.pos = file.end = 0;
    file.mode = mode;
    if (!file.codepage) file.codepage = ps_default_codepage;
    file.open_fn(file);
    if (ps_ioerror) {
        file.mode = ps_fm_closed;
        if (check) ps_io_check();
    }
}
PS_RTL void ps_flush(PsFile& file, bool check) {
    if (!ps_text_ready(file, true, check)) return;
    if (file.io_fn) file.io_fn(file);
    else ps_io_fail(101, check);
    if (check) ps_io_check();
}
PS_LOCAL void ps_finish_text(PsFile& file) {
    if (file.mode == ps_fm_output && file.io_fn) file.io_fn(file);
}

PS_LOCAL void ps_put(PsFile& file, const char* text, intptr_t n, bool check) {
    while (n > 0) {
        if (file.pos == file.size && file.io_fn) {
            file.io_fn(file);
            if (ps_io_pending(check)) return;
        }
        if (!file.buf || file.pos < 0 || file.pos >= file.size) { ps_io_fail(101, check); return; }
        intptr_t count = file.size - file.pos;
        if (count > n) count = n;
        if (text) { memcpy(file.buf + file.pos, text, count); text += count; }
        else memset(file.buf + file.pos, ' ', count);
        file.pos += count;
        n -= count;
    }
}
// Field widths count the source string's code units, before transcoding.
PS_LOCAL bool ps_field(PsFile& file, intptr_t n, int width, bool check) {
    if (!ps_text_ready(file, true, check)) return false;
    if (width > n) ps_put(file, nullptr, width - n, check);
    return !ps_ioerror && n;
}
PS_RTL void ps_write(PsFile& file, const PsStr& text, int width, bool check) {
    if (ps_field(file, text.size(), width, check)) ps_put(file, text.data(), text.size(), check);
}
template<class C> void ps_write_text(PsFile& file, const PsText<C>& text, int width, bool check) {
    if (!ps_field(file, text.size(), width, check)) return;
    if constexpr (sizeof(C) == 1) {
        if (file.codepage == text.code_page() || file.codepage == 65535) {
            ps_put(file, text.data(), text.size(), check);
            return;
        }
    }
    uint16_t cp = file.codepage == 65535 ? ps_default_codepage : file.codepage;
    if (cp != 65001 && !ps_single_byte(cp)) { ps_io_fail(106, check); return; }
    PsStr bytes = ps_encode_text(PsWide(text), cp);
    ps_put(file, bytes.data(), bytes.size(), check);
}
// Write and WriteLn invoke FlushFunc once, after all their arguments.
PS_RTL void ps_end_write(PsFile& file, bool line, bool check) {
    if (!ps_text_ready(file, true, check)) return;
    if (line) ps_put(file, file.line_end.data(), file.line_end.size(), check);
    if (file.flush_fn && !ps_ioerror) file.flush_fn(file);
    if (check) ps_io_check();
}
// An outstanding acquisition transfers ownership when the handler returns.
PS_RTL void* ps_acquire_exception() {
    if (!ps_except_active) return nullptr;
    ++ps_except_active->acquired;
    return ps_except_active->object;
}
PS_RTL void ps_release_exception() {
    if (ps_except_active && ps_except_active->acquired) --ps_except_active->acquired;
}
PS_RTL void ps_dump_exception(PsFile& file) {
    if (!ps_except_active || file.mode != ps_fm_output) return;
    char text[32];
    int n = snprintf(text, sizeof text, "  %p", ps_except_active->address);
    ps_put(file, text, n, false);
    ps_end_write(file, true, false);
}
template<class C> PsText<C> ps_pad(const PsText<C>& s, int width) {
    if (s.size() >= width) return s;
    return ps_repeat(C(' '), width - s.size()) + s;
}
PS_RTL PsStr ps_fmt_enum(int64_t value, int width, std::initializer_list<PsEnumName> names) {
    for (auto item : names) if (item.value == value) {
        PsStr s(item.name);
        if (s.size() >= width) return s;
        return s + ps_repeat(' ', width - s.size());
    }
    return ps_int_to_str(value);
}
template<class T>
intptr_t ps_val_enum(const char* s, T& out, std::initializer_list<PsEnumName> names) {
    intptr_t start = 0, best = 0;
    while (s[start] == ' ' || s[start] == '\t') ++start;
    for (auto item : names) {
        intptr_t i = 0;
        while (item.name[i] && ps_upcase(item.name[i]) == ps_upcase(s[start+i])) ++i;
        if (!item.name[i] && !s[start+i]) { out = T(item.value); return 0; }
        if (i > best) best = i;
    }
    out = T(-1);
    return start + best + 1;
}
template<class T>
intptr_t ps_val_enum(const PsStr& s, T& out, std::initializer_list<PsEnumName> names) {
    return ps_val_enum(s.data(), out, names);
}

// Val reports a one-based error position. Keep Pascal's radix prefixes
// distinct from C syntax, especially a leading zero in a decimal number.
template<class T> intptr_t ps_val_integer(const char* s, T& out) {
    out = 0;
    intptr_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') ++i;
    bool neg = s[i] == '-';
    if (neg || s[i] == '+') ++i;
    if (neg && !std::numeric_limits<T>::is_signed) return i;
    int radix = 10;
    if (s[i] == '$') { radix = 16; ++i; }
    else if (s[i] == '&') { radix = 8; ++i; }
    else if (s[i] == '%') { radix = 2; ++i; }
    else if (s[i] == '0' && ps_upcase(s[i+1]) == 'X') { radix = 16; i += 2; }
    if (!s[i]) return i + 1;
    uint64_t value = 0;
    uint64_t limit = UINT64_MAX >> (64 - 8 * sizeof(T));
    if (std::numeric_limits<T>::is_signed && (neg || radix == 10)) limit = (limit >> 1) + neg;
    for (; s[i]; ++i) {
        char c = ps_upcase(s[i]);
        int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? 10 + c - 'A' : 16;
        if (digit >= radix || value > (limit - digit) / radix) return i + 1;
        value = value * radix + digit;
    }
    out = T(neg ? 0 - value : value);
    return 0;
}
template<class T> intptr_t ps_val_integer(const PsStr& s, T& out) {
    return ps_val_integer(s.data(), out);
}
template<class T> intptr_t ps_val_real(const char* s, T& out) {
    out = T(0);
    intptr_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') ++i;
    if (s[i] == '-' || s[i] == '+') ++i;
    if (s[i] == '0' && ps_upcase(s[i+1]) == 'X') return i + 2;
    char* end;
    double v = strtod(s, &end);
    if (end == s) return i + 1;
    if (ps_upcase(*end) == 'E') {
        ++end;
        if (*end == '+' || *end == '-') ++end;
        return end - s + 1;
    }
    if (*end) return end - s + 1;
    out = T(v);
    return 0;
}
// Parse Currency directly to preserve precision. Use Double only for exponent notation.
PS_RTL intptr_t ps_val_real(const char* s, PsCurrency& out) {
    out = {};
    intptr_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') ++i;
    bool neg = s[i] == '-';
    if (neg || s[i] == '+') ++i;
    unsigned __int128 value = 0;
    int digits = 0, decimals = -1;
    for (; (s[i] >= '0' && s[i] <= '9') || (s[i] == '.' && decimals < 0); ++i) {
        if (s[i] == '.') { decimals = 0; continue; }
        ++digits;
        if (decimals < 0 || decimals < 4) value = value * 10 + (s[i] - '0');
        else if (decimals == 4) value += s[i] >= '5';
        if (decimals >= 0) ++decimals;
        if (value >> 96) return i + 1;
    }
    if (digits && ps_upcase(s[i]) == 'E') {
        double real;
        if (intptr_t code = ps_val_real(s, real)) return code;
        if (!(std::fabs(real) < 922337203685477.5)) return i + 1;
        out = PsCurrency(real);
        return 0;
    }
    if (s[i] || !digits) return i + 1;
    for (int n = decimals < 0 ? 0 : decimals; n < 4; ++n) value *= 10;
    if (value > uint64_t(INT64_MAX) + neg) return i + 1;
    out.value = int64_t(neg ? 0 - uint64_t(value) : uint64_t(value));
    return 0;
}
template<class T> intptr_t ps_val_real(const PsStr& s, T& out) {
    return ps_val_real(s.data(), out);
}
// Round 0.ddd * 10^exponent to count digits, ties away from zero.
// Reserve one leading byte for carry.
PS_RTL char* ps_round_digits(char* digits, int& size, int& exponent, int count) {
    if (count >= size) return digits;
    bool up = count >= 0 && digits[count] >= '5';
    size = count < 0 ? 0 : count;
    for (char* p = digits + size - 1; up; --p) {
        if (p < digits) {
            *--digits = '1';
            ++size, ++exponent;
            break;
        }
        up = *p == '9';
        *p = up ? '0' : *p + 1;
    }
    return digits;
}
// Extract the magnitude as 0.ddd * 10^exponent. Generate 10 digits for
// Single or 17 for Double before rounding to the requested precision.
PS_LOCAL int ps_digits(char* digits, double x, bool single, int& exponent) {
    exponent = 0;
    if (!x || !std::isfinite(x)) return 0;
    char* end = std::to_chars(digits, digits + 32, std::fabs(x), std::chars_format::scientific, single ? 9 : 16).ptr;
    *end = 0;
    char* mark = strchr(digits, 'e');
    exponent = atoi(mark + 1) + 1;
    int size = int(mark - digits) - 1;
    memmove(digits + 1, digits + 2, size - 1);
    return size;
}
PS_RTL PsStr ps_float_digits(double x, uint8_t single, uint8_t full, int32_t& exponent) {
    char buf[40];
    int size = ps_digits(buf + 1, x, single, exponent);
    char* digits = full ? buf + 1 : ps_round_digits(buf + 1, size, exponent, single ? 8 : 15);
    while (size && digits[size - 1] == '0') --size;
    return PsStr(digits, size);
}
PS_RTL PsStr ps_fixed(double v, uint8_t single, int precision) {
    if (!std::isfinite(v)) return PsStr(v != v ? "Nan" : v < 0 ? "-Inf" : "+Inf");
    if (precision > 255) precision = 255;
    int whole, always = single ? 8 : 15;
    char buf[640];
    char* digits = buf + 2;
    int size = ps_digits(digits, v, single, whole);
    if (whole + precision < always - 1) digits = ps_round_digits(digits, size, whole, always);
    digits = ps_round_digits(digits, size, whole, whole + precision);
    char out[640];
    int n = 0;
    if (v < 0) out[n++] = '-';
    if (whole <= 0) out[n++] = '0';
    for (int i = whole < 0 ? whole : 0; i < whole + precision; ++i) {
        if (i == whole) out[n++] = '.';
        out[n++] = i >= 0 && i < size ? digits[i] : '0';
    }
    return PsStr(out, n);
}
PS_RTL PsStr ps_fmt_real(double v, bool single, int width, int precision) {
    char buf[600];
    if (precision >= 0) return ps_fixed(v, single, precision);
    if (!std::isfinite(v)) {
        snprintf(buf, sizeof buf, "%*s", width >= 0 ? width : single ? 16 : 24, ps_fixed(v, single, 0).data());
        return PsStr(buf);
    }
    // Scientific notation always reserves a sign, and pads the exponent
    // to two digits for Single or three for Double.
    int digits = single ? 9 : 16;
    int available = width - (single ? 7 : 8);
    if (width >= 0 && available < digits) digits = available < 1 ? 1 : available;
    snprintf(buf, sizeof buf, "% .*E", digits, v);
    if (!single) {
        char* e = strchr(buf, 'E');
        if (e && strlen(e) == 4) {
            memmove(e + 3, e + 2, 3);
            e[2] = '0';
        }
    }
    return PsStr(buf);
}
PS_RTL PsStr ps_fmt_real(PsCurrency c, bool, int width, int precision) {
    char buf[600];
    unsigned long long n = c.value < 0 ? 0 - (unsigned long long)c.value : c.value;
    if (precision >= 0) {
        int drop = precision < 4 ? 4 - precision : 0;
        unsigned long long unit = 1;
        while (drop--) unit *= 10;
        n = (n / unit + (n % unit * 2 >= unit && unit > 1)) * unit;
        int size = snprintf(buf, sizeof buf, "%s%llu", c.value < 0 ? "-" : "", n / 10000);
        if (precision) snprintf(buf + size, sizeof buf - size, ".%04llu%0*d", n % 10000, precision > 4 ? precision - 4 : 0, 0);
        return PsStr(buf, size + (precision ? precision + 1 : 0));
    }
    int digits = width > 0 ? width - 7 : 18;
    if (digits < 1) digits = 1;
    char text[24];
    int size = snprintf(text, sizeof text, "%llu", n), exponent = n ? size - 5 : 0;
    if (size > digits + 1) {
        unsigned long long unit = 1;
        for (int i = digits + 1; i < size; ++i) unit *= 10;
        int rounded = snprintf(text, sizeof text, "%llu", n / unit + (n % unit * 2 >= unit));
        exponent += rounded - digits - 1;
        size = digits + 1;
    }
    PsStr mantissa = PsStr(text + 1, size - 1) + ps_repeat('0', digits - size + 1);
    snprintf(buf, sizeof buf, "%c%c.%sE%c%02d", c.value < 0 ? '-' : ' ', *text, mantissa.data(),
             exponent < 0 ? '-' : '+', std::abs(exponent));
    return PsStr(buf);
}
PS_LOCAL int ps_get(PsFile& file, bool check) {
    if (file.pos >= file.end) {
        if (!file.io_fn || !file.buf || file.size <= 0) { ps_io_fail(100, check); return EOF; }
        file.io_fn(file);
        if (ps_io_pending(check) || file.pos >= file.end) return EOF;
    }
    return (unsigned char)file.buf[file.pos++];
}
PS_RTL bool ps_eof(PsFile& file, bool eol, bool check, bool seek = false) {
    if (!ps_text_ready(file, false, check)) return true;
    int ch;
    do {
        ch = ps_get(file, check);
    } while (seek && (ch == ' ' || ch == '\t' || (!eol && (ch == '\r' || ch == '\n'))));
    if (ch == EOF) return true;
    --file.pos;
    return eol && (ch == '\r' || ch == '\n');
}
// Read strings through the last character before the line terminator.
// ReadLn consumes that terminator once, after reading *all* arguments.
PS_RTL void ps_line(PsFile& file, PsStr* out, bool check, intptr_t limit = INTPTR_MAX) {
    if (out) out->resize(0);
    if (!ps_text_ready(file, false, check)) return;
    intptr_t len = 0;
    int ch = EOF;
    while (len < limit && (ch = ps_get(file, check)) != EOF && ch != '\r' && ch != '\n') {
        if (!out) continue;
        if (len == out->size()) out->resize(len ? len * 2 : 64);
        out->data()[len++] = char(ch);
    }
    if (out) {
        out->resize(len);
        if (ch == '\r' || ch == '\n') --file.pos;
    } else if (ch == '\r') {
        int next = ps_get(file, check);
        if (next != EOF && next != '\n') --file.pos;
    }
}
PS_RTL void ps_read(PsFile& file, PsStr& out, bool check) {
    ps_line(file, &out, check);
    if (out.ptr && file.codepage != 65535) {
        out.header()->codepage = file.codepage;
        if (file.codepage != ps_default_codepage) ps_set_code_page(out, ps_default_codepage, true);
    }
}
template<int N> void ps_read(PsFile& file, PsShort<N>& out, bool check) {
    PsStr s;
    ps_line(file, &s, check, N);
    ps_store_short(out, PsShort<N>(s));
}
PS_RTL void ps_read(PsFile& file, PsWide& out, bool check) {
    PsStr s;
    ps_line(file, &s, check);
    if (s.ptr) s.header()->codepage = file.codepage;
    out = PsWide(s);
}
PS_RTL void ps_read(PsFile& file, char& out, bool check) {
    out = 0;
    if (!ps_text_ready(file, false, check)) return;
    int ch = ps_get(file, check);
    if (ps_ioerror) return;
    out = ch == EOF ? 26 : char(ch);
}
template<intptr_t N> void ps_read_chars(PsFile& file, PsArray<char,N>& out, bool zero_based, bool check) {
    PsStr s;
    ps_line(file, &s, check, N);
    intptr_t n = s.size();
    if (n) memcpy(out.data(), s.data(), n);
    if (n < N) out[n] = 0;
    else if (zero_based && N) out[N-1] = 0;
}
PS_RTL void ps_enable_multibyte_input() { ps_multibyte_input = true; }
PS_RTL void ps_read(PsFile& file, char16_t& out, bool check) {
    char bytes[4];
    ps_read(file, bytes[0], check);
    unsigned first = (unsigned char)bytes[0];
    if (first < 128) { out = char16_t(first); return; }
    if (ps_single_byte(file.codepage)) {
        out = char16_t(ps_decode_byte(first, file.codepage));
        return;
    }
    if (!ps_multibyte_input) { out = char16_t(first); return; }
    if (first < 194 || first > 244) { ps_io_fail(106, check); return; }
    int n = first < 224 ? 2 : first < 240 ? 3 : 4;
    for (int i = 1; i < n; ++i) ps_read(file, bytes[i], check);
    intptr_t used = 0;
    unsigned cp = ps_decode(bytes, used, n, 65001);
    if (used != n || cp > 65535) { ps_io_fail(106, check); return; }
    out = char16_t(cp);
}
// FPC reads up to a ShortString's worth of non-space bytes. Leave the
// delimiter for the next argument and validate the entire token with Val.
PS_RTL bool ps_read_token(PsFile& file, char* token, bool check) {
    if (!ps_text_ready(file, false, check)) return false;
    int ch;
    do { ch = ps_get(file, check); } while (ch != EOF && ch <= ' ');
    int n = 0;
    while (ch > ' ') {
        token[n++] = char(ch);
        if (n == 255) break;
        ch = ps_get(file, check);
    }
    if (ch != EOF && ch <= ' ') --file.pos;
    if (ps_ioerror) return false;
    token[n] = 0;
    return true;
}
template<class T> void ps_read_number(PsFile& file, T& value, bool check) {
    char token[256];
    value = 0;
    if (!ps_read_token(file, token, check)) return;
    intptr_t code;
    if constexpr (std::is_floating_point_v<T>) code = ps_val_real(token, value);
    else code = token[0] ? ps_val_integer(token, value) : 0;
    if (code) ps_io_fail(106, check);
}
template<class T> void ps_read_enum(PsFile& file, T& out, std::initializer_list<PsEnumName> names, bool check) {
    char token[256];
    if (ps_read_token(file, token, check) && ps_val_enum(token, out, names)) ps_io_fail(106, check);
}
