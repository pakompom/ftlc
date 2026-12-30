#include <charconv>
#include <pthread.h>
#include <unistd.h>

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
// The class constructor or destructor of a specialization that the startup
// code does not know. It runs together with those of the generic's unit.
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
// Construct in the order of registration and destroy in the opposite one.
PS_RTL void ps_run_late_classes(uint64_t unit, bool finish) {
    auto* p = ps_late_class;
    if (!finish) while (p && p->next) p = p->next;
    for (; p; p = finish ? p->next : p->after)
        if (p->unit == unit && p->finish == finish) p->run();
}
// Units started so far, in order. Each entry leaves the list before it runs,
// so Halt inside a finalization section continues with the remaining ones.
PS_RTL void ps_shutdown() {
    while (void* p = ps_exitproc) {
        ps_exitproc = nullptr;
        ((void(*)())p)();
    }
    while (ps_finish_count) ps_finish[--ps_finish_count]();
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
struct PsTypeInfo {
    uint8_t kind;
    PsShort<255> name;
    const PsEnumName* entries;
    intptr_t count;
};
template<uint64_t Id> void* ps_typeinfo(uint8_t kind, const char* name,
                                   const PsEnumName* entries = nullptr, intptr_t count = 0) {
    static PsTypeInfo info{kind, PsShort<255>(name), entries, count};
    return &info;
}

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

// Pascal's untyped formal arguments denote storage, including unaligned
// fields. Never read the first element just to compute the address.
template<class T> const void* ps_const_address(const T& x) { return &x; }
PS_RTL void ps_move(const void* src, void* dst, intptr_t count) {
    if (count > 0) memmove(dst, src, size_t(count));
}
PS_RTL void ps_fill(void* dst, intptr_t count, int byte) {
    if (count > 0) memset(dst, byte, size_t(count));
}
template<class T> void ps_fill_words(void* dst, intptr_t count, T value) {
    for (intptr_t i = 0; i < count; ++i) memcpy((char*)dst + sizeof(T)*i, &value, sizeof(T));
}
template<class T> T ps_load_word(const void* src, intptr_t i) {
    T value;
    memcpy(&value, (const char*)src + sizeof(T)*i, sizeof(T));
    return value;
}
template<class T> intptr_t ps_index(const void* src, intptr_t count, T value) {
    for (intptr_t i = 0; i < count; ++i)
        if (ps_load_word<T>(src, i) == value) return i;
    return -1;
}
template<class T> intptr_t ps_compare_words(const void* a, const void* b, intptr_t count) {
    for (intptr_t i = 0; i < count; ++i) {
        T x = ps_load_word<T>(a, i), y = ps_load_word<T>(b, i);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}
PS_RTL bool ps_equal(const void* a, const void* b, intptr_t count) {
    return count <= 0 || memcmp(a, b, size_t(count)) == 0;
}
PS_RTL intptr_t ps_compare_byte(const void* a, const void* b, intptr_t count) {
    int result = count > 0 ? memcmp(a, b, size_t(count)) : 0;
    return (result > 0) - (result < 0);
}
PS_RTL int ps_free_mem(void* p, intptr_t size = 0) { ps_dealloc(p); return 0; }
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

struct PsFile {
    FILE* stream = nullptr;
    PsStr path;
    bool assigned = false, output = false;
};
#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern PsFile ps_input, ps_output, ps_erroutput;
extern thread_local int ps_ioerror;
#else
PsFile ps_input{stdin,{},true}, ps_output{stdout,{},true,true}, ps_erroutput{stderr,{},true,true};
thread_local int ps_ioerror;
#endif
PS_RTL void ps_dump_exception(PsFile& file) {
    // At present the exception carries only the raise site.
    if (ps_except_active && file.stream)
        fprintf(file.stream, "  %p\n", ps_except_active->address);
}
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
PS_RTL bool ps_text_ready(PsFile& file, bool output, bool check) {
    if (ps_io_pending(check)) return false;
    if (!file.stream) ps_io_fail(103, check);
    else if (file.output != output) ps_io_fail(output ? 105 : 104, check);
    else return true;
    return false;
}
PS_RTL void ps_assign(PsFile& file, const PsStr& path) {
    file.path = path;
    file.stream = nullptr;
    file.assigned = true;
}
PS_RTL void ps_close(PsFile& file, bool check) {
    if (ps_io_pending(check)) return;
    if (!file.stream) { ps_io_fail(103, check); return; }
    // The host runtime still owns the original standard streams.
    int failed = file.stream == stdin ? 0
        : file.stream == stdout || file.stream == stderr ? fflush(file.stream) : fclose(file.stream);
    file.stream = nullptr;
    if (failed) ps_io_fail(101, check);
}
PS_RTL void ps_open(PsFile& file, const char* mode, bool check) {
    if (ps_io_pending(check)) return;
    if (!file.assigned) { ps_io_fail(102, check); return; }
    if (file.stream) ps_close(file, check);
    if (ps_ioerror) return;
    file.output = *mode != 'r';
    if (file.path.size()) file.stream = fopen(file.path.data(), mode);
    else {
        // Assign(F,'') uses the same descriptor as Input or Output, with
        // independent buffering and lifetime for the new Pascal text file.
        bool input = *mode == 'r';
        int fd = dup(input ? 0 : 1);
        if (fd >= 0) {
            file.stream = fdopen(fd, input ? "rb" : "wb");
            if (!file.stream) close(fd);
        }
    }
    if (!file.stream) ps_io_fail(errno == ENOENT ? 2 : 5, check);
}
PS_RTL void ps_flush(PsFile& file, bool check) {
    if (ps_text_ready(file, true, check) && fflush(file.stream)) ps_io_fail(101, check);
}
PS_RTL void ps_write(PsFile& file, const PsStr& text, int width, bool check) {
    if (!ps_text_ready(file, true, check)) return;
    FILE* f = file.stream;
    for (intptr_t i = text.size(); i < width; ++i) {
        if (fputc(' ', f) < 0) { ps_io_fail(101, check); return; }
    }
    if (text.size() && fwrite(text.data(), 1, text.size(), f) != size_t(text.size()))
        ps_io_fail(101, check);
}
PS_RTL PsStr ps_pad(const PsStr& s, int width) {
    if (s.size() >= width) return s;
    return ps_repeat(' ', width - s.size()) + s;
}
PS_RTL PsStr ps_enum_name(const void* type, int value) {
    auto info = (const PsTypeInfo*)type;
    if (info->kind == 1) return ps_int_to_str(value);
    for (intptr_t i = 0; i < info->count; ++i)
        if (info->entries[i].value == value) return PsStr(info->entries[i].name);
    return {};
}
PS_RTL int ps_enum_value(const void* type, const PsStr& name) {
    auto info = (const PsTypeInfo*)type;
    for (intptr_t i = 0; i < info->count; ++i) {
        const char* key = info->entries[i].name;
        intptr_t j = 0;
        while (key[j] && j < name.size() && ps_upcase(key[j]) == ps_upcase(name[j])) ++j;
        if (!key[j] && j == name.size()) return info->entries[i].value;
    }
    return -1;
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
// A Currency has more digits than a Double, which only serves exponents.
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
// Round to count digits, half away from zero. The digits belong to a number
// 0.ddd * 10^exponent and have room for a carry in front of them.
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
// The significant digits of |x| = 0.ddd * 10^exponent without trailing
// zeros. A type stores more digits than it always preserves, 17 rather than
// 15 for a Double. The extra ones only count for text that shows them, and
// have already been rounded away in anything shorter.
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
PS_RTL PsStr ps_float_digits(double x, bool single, bool full, int32_t& exponent) {
    char buf[40];
    int size = ps_digits(buf + 1, x, single, exponent);
    char* digits = full ? buf + 1 : ps_round_digits(buf + 1, size, exponent, single ? 8 : 15);
    while (size && digits[size - 1] == '0') --size;
    return PsStr(digits, size);
}
PS_RTL PsStr ps_fixed(double v, bool single, int precision) {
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
PS_RTL bool ps_eof(PsFile& file, bool eol, bool check, bool seek = false) {
    if (!ps_text_ready(file, false, check)) return true;
    int ch;
    do {
        ch = fgetc(file.stream);
    } while (seek && (ch == ' ' || ch == '\t' || (!eol && (ch == '\r' || ch == '\n'))));
    if (ch == EOF) {
        if (ferror(file.stream)) ps_io_fail(100, check);
        return true;
    }
    ungetc(ch, file.stream);
    return eol && (ch == '\r' || ch == '\n');
}
// Read strings through the last character before the line terminator.
// ReadLn consumes that terminator once, after reading *all* arguments.
PS_RTL void ps_line(PsFile& file, PsStr* out, bool check, intptr_t limit = INTPTR_MAX) {
    if (out) out->resize(0);
    if (!ps_text_ready(file, false, check)) return;
    FILE* f = file.stream;
    intptr_t len = 0;
    int ch = EOF;
    while (len < limit && (ch = fgetc(f)) != EOF && ch != '\r' && ch != '\n') {
        if (!out) continue;
        if (len == out->size()) out->resize(len ? len * 2 : 64);
        out->data()[len++] = char(ch);
    }
    if (out) {
        out->resize(len);
        if (ch == '\r' || ch == '\n') ungetc(ch, f);
    } else if (ch == '\r') {
        int next = fgetc(f);
        if (next != EOF && next != '\n') ungetc(next, f);
    }
    if (ferror(f)) ps_io_fail(100, check);
}
PS_RTL void ps_read(PsFile& file, PsStr& out, bool check) { ps_line(file, &out, check); }
template<int N> void ps_read(PsFile& file, PsShort<N>& out, bool check) {
    PsStr s;
    ps_line(file, &s, check, N);
    out = PsShort<N>(s);
}
PS_RTL void ps_read(PsFile& file, PsWide& out, bool check) {
    PsStr s;
    ps_line(file, &s, check);
    out = PsWide(s);
}
PS_RTL void ps_read(PsFile& file, char& out, bool check) {
    out = 0;
    if (!ps_text_ready(file, false, check)) return;
    int ch = fgetc(file.stream);
    if (ch == EOF && ferror(file.stream)) { ps_io_fail(100, check); return; }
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
PS_RTL void ps_read_wide(PsFile& file, char16_t& out, bool multibyte, bool check) {
    char bytes[4];
    ps_read(file, bytes[0], check);
    unsigned first = (unsigned char)bytes[0];
    if (!multibyte || first < 128) { out = char16_t(first); return; }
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
    do { ch = fgetc(file.stream); } while (ch != EOF && ch <= ' ');
    int n = 0;
    while (ch > ' ') {
        token[n++] = char(ch);
        if (n == 255) break;
        ch = fgetc(file.stream);
    }
    if (ch != EOF && ch <= ' ') ungetc(ch, file.stream);
    if (ferror(file.stream)) { ps_io_fail(100, check); return false; }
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
