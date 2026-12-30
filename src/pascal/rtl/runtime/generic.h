
// Default comparison, equality and hashing of any type in the generic
// containers. Text compares by content and numbers by value. A dynamic array
// compares the bytes of its elements. References compare by identity and
// every other type by its bytes.
template<class T> constexpr bool ps_is_dynamic = false;
template<class T> constexpr bool ps_is_dynamic<PsDyn<T>> = true;
template<class T> int ps_compare_values(const T& a, const T& b) {
    if constexpr (std::is_same_v<T, char>) return (int)(unsigned char)a - (int)(unsigned char)b; // AnsiChar has no sign
    else if constexpr (ps_is_dynamic<T>) {
        intptr_t n = a.size() < b.size() ? a.size() : b.size();
        int order = n ? memcmp((const void*)a.data(), (const void*)b.data(), n * sizeof(*a.data())) : 0;
        return order ? (order > 0) - (order < 0) : (a.size() > b.size()) - (a.size() < b.size());
    } else if constexpr (requires { a.compare(b); }) {
        int n = a.compare(b);
        return (n > 0) - (n < 0);
    } else if constexpr (requires { a < b; }) return (b < a) - (a < b);
    else {
        int n = memcmp((const void*)&a, (const void*)&b, sizeof(T));
        return (n > 0) - (n < 0);
    }
}
template<class T> bool ps_equal_values(const T& a, const T& b) {
    if constexpr (std::is_arithmetic_v<T> || std::is_pointer_v<T> || std::is_enum_v<T>) return a == b;
    else return !ps_compare_values(a, b);
}

inline uint32_t ps_hash_bits(uint64_t x) {
    x = (x ^ (x >> 32)) * 0x9e3779b97f4a7c15;
    return uint32_t(x >> 32);
}
inline uint32_t ps_hash_bytes(const void* data, intptr_t size) {
    auto* p = (const unsigned char*)data;
    uint64_t h = 0x9e3779b97f4a7c15 ^ (uint64_t)size;
    for (; size >= 8; size -= 8, p += 8) {
        uint64_t word;
        memcpy(&word, p, 8);
        h = (h ^ word) * 0xff51afd7ed558ccd;
        h ^= h >> 32;
    }
    uint64_t tail = 0;
    if (size) memcpy(&tail, p, (size_t)size);
    return ps_hash_bits((h ^ tail) * 0xff51afd7ed558ccd);
}
template<class T> int32_t ps_hash_value(const T& v) {
    if constexpr (std::is_floating_point_v<T>) {
        double d = v == 0 ? 0.0 : (double)v; // both zeros are equal
        return (int32_t)ps_hash_bytes(&d, sizeof d);
    } else if constexpr (std::is_pointer_v<T>) return (int32_t)ps_hash_bits((uint64_t)(uintptr_t)v);
    else if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) return (int32_t)ps_hash_bits((uint64_t)v);
    else if constexpr (std::is_same_v<T, PsStr>) {
        // Equal text can have different bytes in another code page.
        if (v.ptr && v.code_page() != 65001) {
            PsStr text = ps_utf8_encode(v);
            return (int32_t)ps_hash_bytes(text.data(), text.size());
        }
        return (int32_t)ps_hash_bytes(v.data(), v.size());
    } else if constexpr (ps_is_dynamic<T> || requires { v.compare(v); v.data(); v.size(); })
        return (int32_t)ps_hash_bytes(v.data(), v.size() * (intptr_t)sizeof(*v.data()));
    else return (int32_t)ps_hash_bytes(&v, sizeof(T));
}
