struct PsVariant; // defined only when Variant is used

// Managed strings and arrays point to element zero. The header precedes
// the data. A negative reference count marks static storage.
struct PsStringHeader {
    uint16_t codepage, width;
    int32_t refs;
    intptr_t length;
};

// String literals use static storage with copy-on-write semantics.
template<class C, intptr_t N> struct PsLiteral {
    PsStringHeader header;
    C text[N + 1];
};
#define PS_LITERAL(name) (*(const PsStr*)&name)
#define PS_WIDE_LITERAL(name) (*(const PsWide*)&name)

// Inline retain and share the slow release path across string operations.
inline void* ps_retain(void* text) {
    if (text) {
        auto* h = (PsStringHeader*)text - 1;
        if (__atomic_load_n(&h->refs, __ATOMIC_RELAXED) >= 0) __atomic_fetch_add(&h->refs, 1, __ATOMIC_RELAXED);
    }
    return text;
}
PS_LOCAL __attribute__((noinline)) void ps_release_text(void* text) noexcept {
    auto* h = (PsStringHeader*)text - 1;
    // Skip the atomic decrement for a unique owner.
    int32_t refs = __atomic_load_n(&h->refs, __ATOMIC_ACQUIRE);
    if (refs < 0) return;
    if (refs == 1 || __atomic_fetch_sub(&h->refs, 1, __ATOMIC_ACQ_REL) == 1) ps_dealloc(h);
}
PS_LOCAL __attribute__((noinline)) void ps_assign_text(void** place, void* text) noexcept {
    void* old = *place;
    *place = ps_retain(text);
    if (old) ps_release_text(old);
}

#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern bool ps_multibyte_input;
extern uint16_t ps_default_codepage, ps_unicode_codepage;
#elif defined(PS_IMPORT_RUNTIME)
bool ps_multibyte_input;
uint16_t ps_default_codepage = 65001, ps_unicode_codepage = 1200;
#else
static bool ps_multibyte_input;
static uint16_t ps_default_codepage = 65001, ps_unicode_codepage = 1200;
#endif

inline bool ps_single_byte(uint16_t cp) { return cp == 1251 || cp == 1252 || cp == 20127; }

// Legacy single-byte text can be tagged explicitly while normal source and
// UTF8Encode results remain UTF-8. Only the non-contiguous ranges need tables.
PS_LOCAL unsigned ps_decode_byte(unsigned b, uint16_t cp) {
    static const uint16_t cyrillic[] = {
        0x0402, 0x0403, 0x201a, 0x0453, 0x201e, 0x2026, 0x2020, 0x2021,
        0x20ac, 0x2030, 0x0409, 0x2039, 0x040a, 0x040c, 0x040b, 0x040f,
        0x0452, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
        0xfffd, 0x2122, 0x0459, 0x203a, 0x045a, 0x045c, 0x045b, 0x045f,
        0x00a0, 0x040e, 0x045e, 0x0408, 0x00a4, 0x0490, 0x00a6, 0x00a7,
        0x0401, 0x00a9, 0x0404, 0x00ab, 0x00ac, 0x00ad, 0x00ae, 0x0407,
        0x00b0, 0x00b1, 0x0406, 0x0456, 0x0491, 0x00b5, 0x00b6, 0x00b7,
        0x0451, 0x2116, 0x0454, 0x00bb, 0x0458, 0x0405, 0x0455, 0x0457
    };
    static const uint16_t western[] = {
        0x20ac, 0xfffd, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
        0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0xfffd, 0x017d, 0xfffd,
        0xfffd, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
        0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0xfffd, 0x017e, 0x0178
    };
    if (b < 128) return b;
    if (cp == 20127) return '?';
    if (cp == 1251) return b < 192 ? cyrillic[b - 128] : 0x410 + (b - 192);
    return b < 160 ? western[b - 128] : b;
}

PS_LOCAL void* ps_value_resize(void* block, intptr_t count, size_t width, size_t overhead) {
    if (count < 0 || size_t(count) > (size_t(INTPTR_MAX) - overhead) / width)
        throw std::bad_alloc();
    size_t bytes = size_t(count) * width + overhead;
    block = block ? ps_reallocate(block, bytes) : ps_malloc(bytes);
    if (!block) throw std::bad_alloc();
    return block;
}
PS_LOCAL void* ps_value_alloc(intptr_t count, size_t width, size_t overhead) {
    return ps_value_resize(nullptr, count, width, overhead);
}

// Consume a single code point, leaving a malformed continuation for the next
// iteration. Encoded NUL is data, not a terminator for counted strings.
PS_LOCAL unsigned ps_decode(const char* p, intptr_t& i, intptr_t n, uint16_t cp) {
    unsigned first = (unsigned char)p[i++];
    if (first < 128) return first;
    if (ps_single_byte(cp)) return ps_decode_byte(first, cp);
    if (first < 194 || first > 244) return 0xfffd;
    int more = first < 224 ? 1 : first < 240 ? 2 : 3;
    unsigned value = first & (63 >> more);
    for (int k = 0; k < more; ++k) {
        if (i == n) return 0xfffd;
        unsigned b = (unsigned char)p[i];
        if (b < 128 || b >= 192) return 0xfffd;
        if (!k && ((first == 224 && b < 160) || (first == 237 && b >= 160) ||
                   (first == 240 && b < 144) || (first == 244 && b >= 144))) return 0xfffd;
        ++i;
        value = value * 64 + (b & 63);
    }
    return value;
}

PS_LOCAL unsigned ps_decode(const char16_t* p, intptr_t& i, intptr_t n, uint16_t = 1200) {
    unsigned c = p[i++];
    if (c < 0xd800 || c >= 0xe000) return c;
    if (c >= 0xdc00 || i == n || p[i] < 0xdc00 || p[i] >= 0xe000) return 0xfffd;
    return 0x10000 + ((c - 0xd800) << 10) + (p[i++] - 0xdc00);
}

PS_LOCAL int ps_encode(char16_t* p, unsigned c) {
    if (c < 65536) {
        if (p) p[0] = char16_t(c);
        return 1;
    }
    if (p) {
        p[0] = char16_t(0xd800 + ((c - 65536) >> 10));
        p[1] = char16_t(0xdc00 + (c & 1023));
    }
    return 2;
}

PS_LOCAL int ps_encode(char* p, unsigned c) {
    int n = c < 128 ? 1 : c < 2048 ? 2 : c < 65536 ? 3 : 4;
    if (p) {
        for (int i = n - 1; i > 0; --i) {
            p[i] = char(128 | (c & 63));
            c >>= 6;
        }
        p[0] = char((n == 1 ? 0 : n == 2 ? 192 : n == 3 ? 224 : 240) | c);
    }
    return n;
}

template<class T, intptr_t N> struct PsArray;
template<int N> struct PsShort;

// Keep the temporary alive until the routine returns or reuses the slot.
template<class T> T& ps_keep(T& slot, std::type_identity_t<T> value) {
    slot = std::move(value);
    return slot;
}
// Construct on first use. Even an empty value can run a Pascal finalizer.
template<class T> struct PsKept {
    union { T value; };
    bool full = false;
    PsKept() {}
    ~PsKept() { clear(); }
    PsKept(const PsKept&) = delete;
    void* clear() {
        if (full) full = false, value.~T();
        return &value;
    }
    T& fill(T*) {
        full = true;
        return value;
    }
};

// Single character strings also have static storage.
struct PsCharacters {
    struct Entry { PsStringHeader header; char text[8]; } entries[256];
    constexpr PsCharacters() : entries{} {
        for (int i = 0; i < 256; ++i) {
            entries[i].header = {65001, 1, -1, 1};
            entries[i].text[0] = char(i);
        }
    }
};
inline constinit PsCharacters ps_characters;

template<class C> struct PsText {
    C* ptr = nullptr;
    PsStringHeader* header() const { return (PsStringHeader*)ptr - 1; }
    void release() { if (ptr) ps_release_text(ptr); }
    void ps_clear() { release(); ptr = nullptr; }
    // Refer to static characters with a negative reference count.
    constexpr PsText(decltype(nullptr), const C* text) : ptr(const_cast<C*>(text)) {}
    static C* allocate(intptr_t n) {
        if (n <= 0) return nullptr;
        auto h = (PsStringHeader*)ps_value_alloc(n, sizeof(C), sizeof(PsStringHeader) + sizeof(C));
        h->codepage = sizeof(C) == 1 ? 65001 : ps_unicode_codepage;
        h->width = sizeof(C);
        h->refs = 1;
        h->length = n;
        C* p = (C*)(h + 1);
        p[n] = 0;
        return p;
    }

    PsText() = default;
    PsText(const PsText& s) noexcept : ptr((C*)ps_retain(s.ptr)) {}
    PsText(PsText&& s) noexcept : ptr(s.ptr) { s.ptr = nullptr; }
    PsText& operator=(const PsText& s) noexcept {
        ps_assign_text((void**)&ptr, s.ptr);
        return *this;
    }
    PsText& operator=(PsText&& s) noexcept {
        C* old = ptr;
        ptr = s.ptr;
        s.ptr = nullptr;
        if (old) ps_release_text(old);
        return *this;
    }
    ~PsText() { release(); }

    explicit PsText(C c) {
        if constexpr (sizeof(C) == 1) ptr = ps_characters.entries[(unsigned char)c].text;
        else {
            ptr = allocate(1);
            ptr[0] = c;
        }
    }
    explicit PsText(const C* s, intptr_t n = -1) {
        if (n == -1) {
            n = 0;
            if (s) while (s[n]) ++n;
        }
        ptr = allocate(n);
        if (ptr && s) memcpy(ptr, s, n * sizeof(C));
        else if (ptr) memset(ptr, 0, n * sizeof(C));
    }
    template<intptr_t N> explicit PsText(const PsArray<C,N>& a) {
        intptr_t n = 0;
        while (n < N && a[n]) ++n;
        ptr = allocate(n);
        if (ptr) memcpy(ptr, a.data(), n * sizeof(C));
    }
    template<int N> explicit PsText(const PsShort<N>& s) {
        *this = PsText<C>(PsText<char>(s.data(), s.size()));
    }
    // Decode narrow strings using the source code page.
    template<class D> explicit PsText(const PsText<D>& s) {
        intptr_t n = s.size(), len = 0, i = 0;
        if (!n) return;
        uint16_t cp = s.header()->codepage;
        while (i < n) len += ps_encode((C*)nullptr, ps_decode(s.ptr, i, n, cp));
        ptr = allocate(len);
        i = 0;
        intptr_t j = 0;
        while (i < n) j += ps_encode(ptr + j, ps_decode(s.ptr, i, n, cp));
    }

    intptr_t size() const { return ptr ? header()->length : 0; }
    C* raw() const { return ptr; }
    C* data() const {
        static C zero = 0;
        return ptr ? ptr : &zero;
    }
    void resize(intptr_t n, uint16_t initial_cp = 65001) {
        intptr_t len = size();
        bool own = ptr && __atomic_load_n(&header()->refs, __ATOMIC_RELAXED) == 1;
        if (len == n && (own || !ptr)) return;
        if (own && n > 0) {
            auto h = (PsStringHeader*)ps_value_resize(header(), n, sizeof(C), sizeof(PsStringHeader) + sizeof(C));
            h->length = n;
            ptr = (C*)(h + 1);
            if (n > len) memset(ptr + len, 0, (n - len) * sizeof(C));
            ptr[n] = 0;
            return;
        }
        C* next = allocate(n);
        if (next && ptr) ((PsStringHeader*)next)[-1].codepage = header()->codepage;
        else if (next && sizeof(C) == 1) ((PsStringHeader*)next)[-1].codepage = initial_cp;
        intptr_t keep = len < n ? len : n;
        if (keep > 0) memcpy(next, ptr, keep * sizeof(C));
        if (n > keep) memset(next + keep, 0, (n - keep) * sizeof(C));
        release();
        ptr = next;
    }
    const C& operator[](intptr_t i) const { return data()[i]; }
    C& write(intptr_t i) {
        resize(size());
        return data()[i];
    }
    uint16_t code_page() const {
        uint16_t cp = header()->codepage;
        return cp ? cp : ps_default_codepage;
    }
    // Compare decoded characters when code pages differ.
    bool mixed(const PsText& b) const {
        if constexpr (sizeof(C) != 1) return false;
        else return ptr && b.ptr && header()->codepage != b.header()->codepage && code_page() != b.code_page();
    }
    __attribute__((noinline, cold)) int compare_mixed(const PsText& b) const {
        intptr_t i = 0, j = 0, n = size(), m = b.size();
        while (i < n && j < m) {
            unsigned x = ps_decode(ptr, i, n, code_page()), y = ps_decode(b.ptr, j, m, b.code_page());
            if (x != y) return x < y ? -1 : 1;
        }
        return (i < n) - (j < m);
    }
    __attribute__((noinline)) int compare(const PsText& b) const {
        if (ptr == b.ptr) return 0;
        if (mixed(b)) return compare_mixed(b);
        intptr_t len = size(), other = b.size();
        intptr_t n = len < other ? len : other;
        if constexpr (sizeof(C) == 1) {
            if (int order = n ? memcmp(ptr, b.ptr, n) : 0) return order < 0 ? -1 : 1;
        } else for (intptr_t i = 0; i < n; ++i)
            if (ptr[i] != b.ptr[i]) return ptr[i] < b.ptr[i] ? -1 : 1;
        return (len > other) - (len < other);
    }
    __attribute__((noinline)) bool equal(const PsText& b) const {
        if (ptr == b.ptr) return true;
        if (mixed(b)) return !compare_mixed(b);
        intptr_t n = size();
        return n == b.size() && memcmp(ptr, b.ptr, n * sizeof(C)) == 0;
    }
    bool operator==(const PsText& s) const { return equal(s); }
    bool operator!=(const PsText& s) const { return !equal(s); }
    bool operator< (const PsText& s) const { return compare(s) < 0; }
    bool operator<=(const PsText& s) const { return compare(s) <= 0; }
    bool operator> (const PsText& s) const { return compare(s) > 0; }
    bool operator>=(const PsText& s) const { return compare(s) >= 0; }
};
using PsStr = PsText<char>;
using PsWide = PsText<char16_t>;

// One operand of a concatenation, borrowed for the duration of the call.
template<class C> struct PsPart {
    C* ptr;
    PsPart(const PsText<C>& s) : ptr(s.ptr) {}
    static const PsText<C>& view(C* const& text) { return *(const PsText<C>*)&text; }
    intptr_t size() const { return ptr ? ((PsStringHeader*)ptr - 1)->length : 0; }
};

PS_LOCAL void ps_set_code_page(PsStr& s, uint16_t cp, bool convert);
PS_LOCAL char* ps_join_mixed(const PsPart<char>* parts, intptr_t count);

// Share a single nonempty operand. Otherwise allocate once for matching
// code pages and convert mixed encodings separately.
template<class C> __attribute__((noinline))
C* ps_join(const PsPart<C>* parts, intptr_t count) {
    intptr_t total = 0, used = 0;
    C* only = nullptr;
    for (intptr_t i = 0; i < count; ++i) {
        intptr_t n = parts[i].size();
        if (!n) continue;
        if (n > INTPTR_MAX - total) throw std::bad_alloc();
        total += n;
        if (!used++) only = parts[i].ptr;
        else if constexpr (sizeof(C) == 1)
            if (PsPart<C>::view(only).mixed(PsPart<C>::view(parts[i].ptr))) return ps_join_mixed(parts, count);
    }
    if (used < 2) return (C*)ps_retain(only);
    C* text = PsText<C>::allocate(total);
    ((PsStringHeader*)text)[-1].codepage = ((PsStringHeader*)only)[-1].codepage;
    C* to = text;
    for (intptr_t i = 0; i < count; ++i) {
        intptr_t n = parts[i].size();
        if (n) memcpy(to, parts[i].ptr, n * sizeof(C));
        to += n;
    }
    return text;
}
template<class C, intptr_t N> PsText<C> ps_concat(const PsPart<C> (&parts)[N]) {
    PsText<C> result;
    result.ptr = ps_join(parts, N);
    return result;
}
template<class C> PsText<C> operator+(const PsText<C>& a, const PsText<C>& b) { return ps_concat<C>({a, b}); }

// Extend a uniquely owned string in place for S := S + ...
template<class C> __attribute__((noinline))
void ps_append_parts(PsText<C>& s, const PsPart<C>* parts, intptr_t count) {
    auto* h = s.ptr ? s.header() : nullptr;
    bool grow = h && __atomic_load_n(&h->refs, __ATOMIC_ACQUIRE) == 1 && parts[0].ptr == s.ptr;
    intptr_t length = s.size(), total = length;
    for (intptr_t i = 1; grow && i < count; ++i) {
        intptr_t n = parts[i].size();
        grow = parts[i].ptr != s.ptr && n < INTPTR_MAX / 4 && total < INTPTR_MAX / 4 &&
               !s.mixed(PsPart<C>::view(parts[i].ptr));
        total += n;
    }
    if (!grow) {
        C* text = ps_join(parts, count);
        s.release();
        s.ptr = text;
        return;
    }
    h = (PsStringHeader*)ps_reallocate(h, sizeof(PsStringHeader) + (total + 1) * sizeof(C));
    if (!h) throw std::bad_alloc();
    s.ptr = (C*)(h + 1);
    for (intptr_t i = 1; i < count; ++i) {
        intptr_t n = parts[i].size();
        if (n) memcpy(s.ptr + length, parts[i].ptr, n * sizeof(C));
        length += n;
    }
    s.ptr[length] = 0;
    h->length = length;
}
template<class C, intptr_t N> void ps_assign_concat(PsText<C>& s, const PsPart<C> (&parts)[N]) {
    ps_append_parts(s, parts, N);
}
template<class C, intptr_t N> void ps_assign_concat(PsText<C>& s, const PsPart<C> (&parts)[N], PsText<C>& prefix) {
    // The suffix has finished evaluating. If s still owns the saved prefix,
    // drop the temporary reference before checking for unique ownership.
    if (s.ptr == prefix.ptr) prefix.ps_clear();
    ps_append_parts(s, parts, N);
}
template<class C> void ps_unique(PsText<C>& s) { s.resize(s.size()); }

template<class C> __attribute__((noinline)) PsText<C> ps_format_integer(uint64_t n, bool negative) {
    C digits[24];
    int i = 24;
    do digits[--i] = C('0' + n % 10); while (n /= 10);
    if (negative) digits[--i] = '-';
    return PsText<C>(digits + i, 24 - i);
}
inline uint64_t ps_magnitude(int64_t n) { return n < 0 ? 0 - uint64_t(n) : uint64_t(n); }
PS_LOCAL PsStr ps_uint_to_str(uint64_t n) { return ps_format_integer<char>(n, false); }
PS_LOCAL PsStr ps_int_to_str(int64_t n) { return ps_format_integer<char>(ps_magnitude(n), n < 0); }
PS_LOCAL PsWide ps_uint_to_wide(uint64_t n) { return ps_format_integer<char16_t>(n, false); }
PS_LOCAL PsWide ps_int_to_wide(int64_t n) { return ps_format_integer<char16_t>(ps_magnitude(n), n < 0); }

// Substitute '?' for unrepresentable characters.
PS_LOCAL PsStr ps_encode_text(const PsWide& text, uint16_t cp) {
    PsStr out;
    if (ps_single_byte(cp)) {
        intptr_t i = 0, n = 0, size = text.size();
        out.resize(size);
        while (i < size) {
            unsigned c = ps_decode(text.ptr, i, size);
            if (c < 128 || cp == 20127) {
                out.ptr[n++] = c < 128 ? char(c) : '?';
                continue;
            }
            unsigned b = 128;
            while (b < 256 && ps_decode_byte(b, cp) != c) ++b;
            out.ptr[n++] = char(b == 256 || c == 0xfffd ? '?' : b);
        }
        out.resize(n);
        if (n) out.header()->codepage = cp;
    } else if (cp == 65001) out = PsStr(text);
    else throw std::invalid_argument("Unsupported code page");
    return out;
}
// Wide-to-narrow assignment uses the default code page independently of file and console I/O.
inline PsStr ps_narrow(const PsWide& s) {
    return ps_default_codepage == 65001 ? PsStr(s) : ps_encode_text(s, ps_default_codepage);
}
inline PsStr ps_narrow(const PsStr& s) {
    return !s.ptr || s.code_page() == ps_default_codepage ? s : ps_narrow(PsWide(s));
}
inline PsStr ps_utf8_encode(const PsWide& s) { return PsStr(s); }
inline PsStr ps_utf8_encode(const PsStr& s) {
    return !s.ptr || s.code_page() == 65001 ? s : PsStr(PsWide(s));
}
inline PsWide ps_utf8_decode(PsStr s) {
    if (s.ptr && s.header()->codepage != 65001) {
        ps_unique(s);
        s.header()->codepage = 65001;
    }
    return PsWide(s);
}

template<class C> uint16_t ps_string_code_page(const PsText<C>& s) {
    if (s.raw()) return s.header()->codepage;
    return sizeof(C) == 1 ? ps_default_codepage : ps_unicode_codepage;
}

PS_LOCAL void ps_set_code_page(PsStr& s, uint16_t cp, bool convert) {
    if (!cp) cp = ps_default_codepage;
    if (!s.raw() || cp == ps_string_code_page(s)) return;
    if (convert && cp != 65535) s = ps_encode_text(PsWide(s), cp);
    ps_unique(s);
    s.header()->codepage = cp;
}
// Normalize mixed encodings to the default code page before concatenation.
PS_LOCAL __attribute__((noinline, cold)) char* ps_join_mixed(const PsPart<char>* parts, intptr_t count) {
    PsStr all;
    for (intptr_t i = 0; i < count; ++i) {
        PsStr part(PsPart<char>::view(parts[i].ptr));
        ps_set_code_page(part, ps_default_codepage, true);
        all = all + part;
    }
    char* text = all.ptr;
    all.ptr = nullptr;
    return text;
}
template<class C>
void ps_setstring(PsText<C>& s, const void* ptr, intptr_t count) {
    s = PsText<C>((const C*)ptr, count < 0 ? 0 : count);
}

template<class R, class C>
R ps_copy_span(const C* data, intptr_t size, intptr_t start, intptr_t count, bool terminated = false) {
    intptr_t i = start <= 1 ? 0 : start - 1;
    if (count > size - i) count = size - i;
    if (count <= 0) return {};
    if (terminated) {
        intptr_t n = 0;
        while (n < i + count && data[n]) ++n;
        if (n <= i) return {};
        count = n - i;
    }
    return R(data + i, count);
}

template<class R, class C, intptr_t N>
R ps_copy_chars(const PsArray<C,N>& a, bool terminated, intptr_t start = 1, intptr_t count = INTPTR_MAX) {
    return ps_copy_span<R>(a.data(), N, start, count, terminated);
}

template<class C>
PsText<C> ps_copy(const PsText<C>& s, intptr_t start, intptr_t count = INTPTR_MAX) {
    auto result = ps_copy_span<PsText<C>>(s.ptr, s.size(), start, count);
    if (result.ptr) result.header()->codepage = s.header()->codepage;
    return result;
}

template<class C>
intptr_t ps_pos(const PsText<C>& needle, const PsText<C>& s, intptr_t start = 1) {
    intptr_t n = needle.size(), last = s.size() - n;
    if (n == 0 || start < 1) return 0;
    for (intptr_t i = start - 1; i <= last; ++i)
        if (s.ptr[i] == needle.ptr[0] && memcmp(s.ptr + i, needle.ptr, n * sizeof(C)) == 0) return i + 1;
    return 0;
}

template<class C>
void ps_delete(PsText<C>& s, intptr_t start, intptr_t count) {
    intptr_t n = s.size();
    if (start < 1 || start > n || count <= 0) return;
    intptr_t i = start - 1;
    if (count >= n - i) s.resize(i);
    else s = ps_copy(s, 1, i) + ps_copy(s, start + count);
}

template<class C>
void ps_insert(const PsText<C>& src, PsText<C>& dst, intptr_t start) {
    if (!src.size()) return;
    if (start <= 1) dst = src + dst;
    else if (start > dst.size()) dst = dst + src;
    else dst = ps_copy(dst, 1, start - 1) + src + ps_copy(dst, start);
}

// ShortString[N] stores a length byte at s[0] and N data bytes, with no reserved terminator.
template<int N> struct PsShort {
    static_assert(N >= 0 && N <= 255);
    char bytes[N + 1];
    PsShort() = default;
    explicit PsShort(const char* src, intptr_t n = -1) {
        if (n < 0) {
            n = 0;
            if (src) while (n < N && src[n]) ++n;
        }
        if (n > N) n = N;
        bytes[0] = char(n);
        if (src && n) memcpy(bytes + 1, src, n);
        if (n < N) bytes[n + 1] = 0;
    }
    explicit PsShort(char c) : PsShort(&c, 1) {}
    explicit PsShort(const PsStr& s) : PsShort(s.data(), s.size()) {}
    explicit PsShort(const PsWide& s) : PsShort(PsStr(s)) {}
    template<int M> explicit PsShort(const PsShort<M>& s) : PsShort(s.data(), s.size()) {}
    intptr_t size() const { return (unsigned char)bytes[0]; }
    char* data() const { return const_cast<char*>(bytes + 1); }
    char* raw() const { return data(); }
    const char& operator[](intptr_t i) const { return bytes[i + 1]; }
    char& write(intptr_t i) { return bytes[i + 1]; }
    template<int M> int compare(const PsShort<M>& s) const {
        intptr_t n = size(), m = s.size();
        // memcmp includes embedded zeros and compares unsigned bytes.
        int order = memcmp(data(), s.data(), n < m ? n : m);
        return order ? order : (n > m) - (n < m);
    }
    void resize(intptr_t n) {
        if (n < 0) n = 0;
        if (n > N) n = N;
        if (n > size()) memset(data() + size(), 0, n - size());
        bytes[0] = char(n);
    }
};
// Memory reached through a pointer can end after the last used character.
template<int N> void ps_store_short(PsShort<N>& to, const PsShort<N>& from) {
    memmove(to.bytes, from.bytes, size_t(from.size() + 1));
}

template<int N> void ps_setstring(PsShort<N>& dst, const void* src, intptr_t count) {
    ps_store_short(dst, PsShort<N>((const char*)src, count < 0 ? 0 : count));
}
template<int N> PsShort<255> ps_copy(const PsShort<N>& s, intptr_t start, intptr_t count = INTPTR_MAX) {
    return ps_copy_span<PsShort<255>>(s.data(), s.size(), start, count);
}
template<int N> void ps_delete(PsShort<N>& s, intptr_t start, intptr_t count) {
    PsStr text(s);
    ps_delete(text, start, count);
    ps_store_short(s, PsShort<N>(text));
}
template<int N> void ps_insert(const PsStr& src, PsShort<N>& dst, intptr_t start) {
    PsStr text(dst);
    ps_insert(src, text, start);
    ps_store_short(dst, PsShort<N>(text));
}

// The frontend rebases indices. Fixed arrays store only elements, even in packed records.
template<class T, intptr_t N> struct PsArray {
    T elements[N];
    void ps_clear() { for (intptr_t i = 0; i < N; ++i) elements[i].ps_clear(); }
    void ps_start() { for (intptr_t i = 0; i < N; ++i) elements[i].ps_start(); }
    void ps_finish() { for (intptr_t i = 0; i < N; ++i) elements[i].ps_finish(); }
    intptr_t size() const { return N; }
    T* data() const { return const_cast<T*>(elements); }
    T* raw() const { return data(); }
    T& operator[](intptr_t i) { return elements[i]; }
    const T& operator[](intptr_t i) const { return elements[i]; }
};

// Store consecutive ordinals low bit first. The last element can end in
// the last byte of a page, so access only bytes that overlap the element.
template<class T, intptr_t N, unsigned Bits> struct PsBitArray {
    uint8_t bytes[(N / 8) * Bits + ((N % 8) * Bits + 7) / 8];
    intptr_t size() const { return N; }
    uint8_t* raw() const { return const_cast<uint8_t*>(bytes); }
    T operator[](uintptr_t i) const {
        uintptr_t bit = i * Bits;
        const uint8_t* src = bytes + bit / 8;
        unsigned shift = bit % 8;
        uint64_t value = *src >> shift;
        if constexpr (8 % Bits != 0)
            for (unsigned n = 8 - shift; n < Bits; n += 8) value |= uint64_t(*++src) << n;
        if constexpr (std::is_signed_v<T> && !std::is_same_v<T, char>)
            return T(int64_t(value << (64 - Bits)) >> (64 - Bits));
        return T(value & ((uint64_t(1) << Bits) - 1));
    }

    struct Element {
        PsBitArray* array;
        uintptr_t index;
        T get() const { return (*array)[index]; }
        void put(T value) const {
            uintptr_t bit = index * Bits;
            uint8_t* dst = array->bytes + bit / 8;
            unsigned shift = bit % 8;
            uint64_t data = value;
            unsigned left = Bits;
            do {
                unsigned n = 8 % Bits == 0 || left < 8 - shift ? left : 8 - shift;
                unsigned mask = ((1u << n) - 1) << shift;
                *dst = (*dst & ~mask) | ((data << shift) & mask);
                ++dst;
                data >>= n;
                left -= n;
                shift = 0;
            } while (left);
        }
    };
    Element write(uintptr_t i) { return {this, i}; }
};

template<class A, class C> A ps_char_array(const PsText<C>& s) {
    A result{};
    intptr_t n = s.size() < result.size() ? s.size() : result.size();
    if (n > 0) memcpy(result.elements, s.data(), n * sizeof(C));
    return result;
}

// Clear elements in Pascal order before C++ destroys them in reverse.
// Use ps_dispose for heap accounting.
template<class T, intptr_t N> void ps_dispose_ordered(PsArray<T,N>* p) {
    if (p) p->ps_clear();
    ps_dispose(p);
}

struct PsDynHeader { intptr_t refs, high; };

PS_LOCAL __attribute__((noinline)) void ps_release_block(PsDynHeader* h) noexcept {
    if (__atomic_load_n(&h->refs, __ATOMIC_ACQUIRE) == 1 ||
        __atomic_fetch_sub(&h->refs, 1, __ATOMIC_ACQ_REL) == 1) ps_dealloc(h);
}

// Elements are individually placement-constructed in the backing block.
// For fixed arrays, end the subobject lifetimes in ascending index order.
template<class T> void ps_end_element(T* p) { p->~T(); }
template<class T, intptr_t N> void ps_end_element(PsArray<T,N>* p) {
    for (intptr_t i = 0; i < N; ++i) ps_end_element(p->elements + i);
}

template<class T> struct PsDyn {
    T* ptr = nullptr;
    PsDynHeader* header() const { return (PsDynHeader*)ptr - 1; }
    __attribute__((noinline)) static void release_elements(T* old) {
        auto* h = (PsDynHeader*)old - 1;
        if (__atomic_load_n(&h->refs, __ATOMIC_ACQUIRE) != 1 &&
            __atomic_fetch_sub(&h->refs, 1, __ATOMIC_ACQ_REL) != 1) return;
        for (intptr_t i = 0; i <= h->high; ++i) ps_end_element(old + i);
        ps_dealloc(h);
    }
    static void release(T* old) {
        if constexpr (std::is_trivially_destructible_v<T>) ps_release_block((PsDynHeader*)old - 1);
        else release_elements(old);
    }
    void ps_clear() {
        if (!ptr) return;
        // A destructor may inspect the original handle. Detach first, and
        // finalize elements in Pascal index order before freeing the block.
        auto* old = ptr;
        ptr = nullptr;
        release(old);
    }
    PsDyn() = default;
    PsDyn(decltype(nullptr)) {}
    explicit PsDyn(void* handle) : ptr((T*)handle) {
        if (ptr) __atomic_fetch_add(&header()->refs, 1, __ATOMIC_RELAXED);
    }
    PsDyn(const PsDyn& a) : PsDyn(a.ptr) {}
    PsDyn(PsDyn&& a) : ptr(a.ptr) { a.ptr = nullptr; }
    PsDyn& operator=(const PsDyn& a) {
        PsDyn next(a);
        return *this = (PsDyn&&)next;
    }
    PsDyn& operator=(PsDyn&& a) {
        T* next = a.ptr;
        a.ptr = nullptr;
        ps_clear();
        ptr = next;
        return *this;
    }
    ~PsDyn() { ps_clear(); }
    PsDyn(std::initializer_list<T> a) { reserve(a.size()).append(a.begin(), a.size()); }
    bool operator==(const PsDyn& a) const { return ptr == a.ptr; }
    bool operator!=(const PsDyn& a) const { return ptr != a.ptr; }
    intptr_t size() const { return ptr ? header()->high + 1 : 0; }
    T* raw() const { return ptr; }
    T* data() const { return ptr; }
    T& operator[](intptr_t i) const { return ptr[i]; }

    // Allocate uninitialized storage. append constructs elements in order.
    PsDyn& reserve(intptr_t n) {
        if (n <= 0) return *this;
        auto h = (PsDynHeader*)ps_value_alloc(n, sizeof(T), sizeof(PsDynHeader));
        h->refs = 1;
        h->high = -1;
        ptr = (T*)(h + 1);
        return *this;
    }
    PsDyn& append(const T* from, intptr_t n) {
        if constexpr (std::is_trivially_copyable_v<T>) return take(from, n);
        else for (intptr_t i = 0; i < n; ++i) ::new ((void*)(ptr + ++header()->high)) T(from[i]);
        return *this;
    }
    // Transfer ownership bytewise. Free the source block without destroying moved elements.
    PsDyn& take(const T* from, intptr_t n) {
        if (n > 0) {
            memcpy((void*)(ptr + size()), (const void*)from, n * sizeof(T));
            header()->high += n;
        }
        return *this;
    }
    bool unique() const { return ptr && __atomic_load_n(&header()->refs, __ATOMIC_ACQUIRE) == 1; }
    // All elements of the old block have already been moved or destroyed.
    void adopt(PsDyn& a) {
        ps_dealloc(header());
        ptr = a.ptr;
        a.ptr = nullptr;
    }

    // Element writes modify shared storage. SetLength detaches shared buffers
    // even when the length is unchanged. Value-initialize new elements.
    void resize(intptr_t n) {
        if (!n) { ps_clear(); return; }
        intptr_t old = size(), keep = old < n ? old : n;
        if (unique()) {
            if (n == old) return;
            if constexpr (!std::is_trivially_destructible_v<T>)
                for (intptr_t i = keep; i < old; ++i) ps_end_element(ptr + i);
            header()->high = keep - 1;
            ptr = (T*)((PsDynHeader*)ps_value_resize(header(), n, sizeof(T), sizeof(PsDynHeader)) + 1);
        } else {
            PsDyn result;
            result.reserve(n).append(ptr, keep);
            *this = (PsDyn&&)result;
        }
        for (intptr_t i = keep; i < n; ++i) {
            ::new ((void*)(ptr + i)) T();
            ++header()->high;
        }
    }
    template<class... Dims> void resize(intptr_t n, intptr_t next, Dims... dims) {
        resize(n);
        for (intptr_t i = 0; i < n; ++i) ptr[i].resize(next, dims...);
    }
};

// Concatenating with an empty array shares the other operand's storage.
template<class T> PsDyn<T> ps_concat(const PsDyn<T>& a, const PsDyn<T>& b) {
    if (!b.size()) return a;
    if (!a.size()) return b;
    PsDyn<T> result;
    result.reserve(a.size() + b.size()).append(a.data(), a.size()).append(b.data(), b.size());
    return result;
}

// Open arrays borrow storage only for the duration of a call.
template<class T> struct PsOpen {
    T* ptr = nullptr;
    intptr_t count = 0;
    PsOpen() = default;
    PsOpen(T* p, intptr_t n) : ptr(p), count(n) {}
    PsOpen(const PsDyn<T>& a) : ptr(a.data()), count(a.size()) {}
    template<intptr_t N> PsOpen(const PsArray<T,N>& a) : ptr(a.data()), count(N) {}
    intptr_t size() const { return count; }
    T* data() const { return ptr; }
    T* raw() const { return ptr; }
    T& operator[](intptr_t i) const { return ptr[i]; }
    void ps_clear() { for (intptr_t i = 0; i < count; ++i) ptr[i].ps_clear(); }
};

// Emit guards in reverse order after local initialization so Exit and
// exceptions both finalize locals in declaration order.
template<class T> struct PsOrderedClear {
    T& value;
    ~PsOrderedClear() { value.ps_clear(); }
};

// Storage whose value is constructed and destroyed explicitly.
template<class T> union PsRaw {
    T value;
    constexpr PsRaw() {}
    ~PsRaw() {}
};
template<class T, class F> void ps_each(T* p, intptr_t n, F f) {
    ps_nonnull(p, n > 0);
    for (intptr_t i = 0; i < n; ++i) f(p[i]);
}
template<class T> const T& ps_zeros() {
    alignas(T) static const unsigned char bytes[sizeof(T)]{};
    return *(const T*)bytes;
}
template<class T> struct PsEnd {
    T& value;
    ~PsEnd() noexcept(false) { ps_end_element(&value); }
};

template<class T>
PsDyn<T> ps_copy(const PsOpen<T>& a, intptr_t start = 0, intptr_t count = INTPTR_MAX) {
    PsDyn<T> result;
    if (count <= 0) return result;
    if (start < 0) { count += start; start = 0; }
    if (count > a.size() - start) count = a.size() - start;
    if (count > 0) result.reserve(count).append(a.data() + start, count);
    return result;
}

template<class T>
PsDyn<T> ps_copy(const PsDyn<T>& a, intptr_t start = 0, intptr_t count = INTPTR_MAX) {
    return ps_copy(PsOpen<T>(a), start, count);
}

template<class T, intptr_t N>
PsDyn<T> ps_copy(const PsArray<T,N>& a, intptr_t start = 0, intptr_t count = INTPTR_MAX) {
    return ps_copy(PsOpen<T>(a), start, count);
}

template<class T> void ps_delete(PsDyn<T>& a, intptr_t start, intptr_t count) {
    intptr_t size = a.size();
    if (count <= 0 || start < 0 || start >= size) return;
    if (count >= size - start) { a.resize(start); return; }
    PsDyn<T> result;
    result.reserve(size - count);
    T *from = a.data(), *rest = from + start + count;
    intptr_t tail = size - start - count;
    if (!a.unique()) {
        a = (PsDyn<T>&&)result.append(from, start).append(rest, tail);
        return;
    }
    for (T* p = from + start; p != rest; ++p) ps_end_element(p);
    a.adopt(result.take(from, start).take(rest, tail));
}

// The inserted value may alias an existing element.
template<class T> void ps_insert(const T& value, PsDyn<T>& a, intptr_t start) {
    intptr_t size = a.size();
    if (start < 0) start = 0;
    if (start > size) start = size;
    PsDyn<T> result;
    result.reserve(size + 1);
    T* from = a.data();
    if (a.unique()) a.adopt(result.take(from, start).append(&value, 1).take(from + start, size - start));
    else a = (PsDyn<T>&&)result.append(from, start).append(&value, 1).append(from + start, size - start);
}

// Sets store byte-aligned bitmaps. Min names the lowest representable bit.
template<int Min, int Bytes> struct PsSet {
    alignas(Bytes % 8 == 0 ? 8 : Bytes % 4 == 0 ? 4 : Bytes % 2 == 0 ? 2 : 1)
    unsigned char bits[Bytes];
    // Preserve aggregate storage for sets in variant records.
    template<int Other, int Size> explicit operator PsSet<Other,Size>() const {
        PsSet<Other,Size> result{};
        for (int i = 0; i < Size; ++i) {
            int j = (Other - Min) / 8 + i;
            if (j >= 0 && j < Bytes) result.bits[i] = bits[j];
        }
        return result;
    }
    bool has(intptr_t x) const {
        if (x < Min || x >= Min + 8 * Bytes) return false;
        return (bits[(x - Min) / 8] & (1u << ((x - Min) % 8))) != 0;
    }
    PsSet& add(intptr_t x) {
        if (x >= Min && x < Min + 8 * Bytes) bits[(x - Min) / 8] |= 1u << ((x - Min) % 8);
        return *this;
    }
    PsSet& remove(intptr_t x) {
        if (x >= Min && x < Min + 8 * Bytes) bits[(x - Min) / 8] &= ~(1u << ((x - Min) % 8));
        return *this;
    }
    PsSet& add_range(intptr_t first, intptr_t last) {
        if (first < Min) first = Min;
        if (last >= Min + 8 * Bytes) last = Min + 8 * Bytes - 1;
        for (intptr_t x = first; x <= last; ++x) add(x);
        return *this;
    }
    PsSet operator+(const PsSet& b) const {
        PsSet result;
        for (int i = 0; i < Bytes; ++i) result.bits[i] = bits[i] | b.bits[i];
        return result;
    }
    PsSet operator-(const PsSet& b) const {
        PsSet result;
        for (int i = 0; i < Bytes; ++i) result.bits[i] = bits[i] & ~b.bits[i];
        return result;
    }
    PsSet operator*(const PsSet& b) const {
        PsSet result;
        for (int i = 0; i < Bytes; ++i) result.bits[i] = bits[i] & b.bits[i];
        return result;
    }
    PsSet operator^(const PsSet& b) const {
        PsSet result;
        for (int i = 0; i < Bytes; ++i) result.bits[i] = bits[i] ^ b.bits[i];
        return result;
    }
    bool operator==(const PsSet& b) const { return memcmp(bits, b.bits, Bytes) == 0; }
    bool operator!=(const PsSet& b) const { return !(*this == b); }
    bool operator<=(const PsSet& b) const {
        for (int i = 0; i < Bytes; ++i) if (bits[i] & ~b.bits[i]) return false;
        return true;
    }
    bool operator>=(const PsSet& b) const { return b <= *this; }
};
