// Included only in programs that use the type Variant. This file stores,
// copies and releases one. What operations do with it is in the Variants unit.
struct PsVariant {
    uint16_t type, reserved[3];
    union { int64_t integer; double real; float single; void* pointer; };
    void* extra; // the size of a TVarData
    PsVariant() : type(0), reserved{}, integer(0), extra(nullptr) {}
    PsVariant(uint16_t t, int64_t v) : type(t), reserved{}, integer(v), extra(nullptr) {}
    PsVariant(const PsVariant& other) : PsVariant() { copy(other); }
    PsVariant(PsVariant&& other) noexcept { take(other); }
    ~PsVariant() { release(); }
    PsVariant& operator=(const PsVariant& other) {
        if (this == &other) return *this;
        PsVariant value(other);
        release();
        take(value);
        return *this;
    }
    PsVariant& operator=(PsVariant&& other) noexcept {
        if (this == &other) return *this;
        PsVariant old((PsVariant&&)*this);
        take(other);
        return *this;
    }
    void ps_clear() { release(); type = 0; }
    // Olestr, Unknown and the types from varString on refer to memory.
    bool owns() const { return type >= 256 || type == 8 || type == 9 || type == 13; }
    void release() noexcept { if (owns()) free_contents(); }
    void take(PsVariant& other) noexcept {
        memcpy((void*)this, &other, sizeof *this);
        other.type = 0;
    }
    void copy(const PsVariant& other) {
        if (other.owns()) copy_contents(other);
        else memcpy((void*)this, &other, sizeof *this);
    }
    void free_contents() noexcept;
    void copy_contents(const PsVariant& other);
};

// The layout of TVarArray. The elements follow each other with the first
// index changing fastest.
struct PsVarArray {
    uint16_t dimensions, flags;
    int32_t size, locks;
    void* data;
    struct Bound { int32_t count, low; } bounds[1];
    int64_t count() const {
        int64_t n = 1;
        for (int i = 0; i < dimensions; ++i) n *= bounds[i].count;
        return n;
    }
};
enum { ps_var_array = 0x2000, ps_var_reference = 0x4000 };
template<class F> void ps_each_element(uint16_t type, void* data, int64_t count, F&& use) {
    switch (type & 0xfff) {
        case 8: for (int64_t i = 0; i < count; ++i) use(((PsWide*)data)[i]); break;
        case 9: case 13: for (int64_t i = 0; i < count; ++i) use(((PsInterface*)data)[i]); break;
        case 12: for (int64_t i = 0; i < count; ++i) use(((PsVariant*)data)[i]); break;
        case 256: for (int64_t i = 0; i < count; ++i) use(((PsStr*)data)[i]); break;
    }
}
PS_RTL void ps_free_variant_array(uint16_t type, PsVarArray* a) {
    ps_each_element(type, a->data, a->count(), [](auto& item) { item.ps_clear(); });
    ::free(a->data);
    ::free(a);
}
// Copies the first elements. The bounds can have another last dimension.
PS_RTL PsVarArray* ps_new_variant_array(uint16_t type, const PsVarArray* shape, const PsVarArray* from) {
    size_t head = offsetof(PsVarArray, bounds) + shape->dimensions * sizeof(PsVarArray::Bound);
    auto* a = (PsVarArray*)::calloc(1, head);
    memcpy((void*)a, shape, head);
    a->locks = 0;
    int64_t n = a->count(), known = from ? from->count() : 0;
    if (known > n) known = n;
    a->data = ::calloc(n > 0 ? n : 1, a->size);
    if (!known) return a;
    if (int kind = type & 0xfff; kind == 8 || kind == 9 || kind == 12 || kind == 13 || kind == 256) {
        char* source = (char*)from->data;
        ps_each_element(type, a->data, known, [&](auto& item) {
            item = *(std::remove_reference_t<decltype(item)>*)source;
            source += sizeof item;
        });
    } else memcpy(a->data, from->data, known * a->size);
    return a;
}
inline void PsVariant::free_contents() noexcept {
    uint16_t t = type;
    type = 0;
    if (t & ps_var_reference) return;
    if (t & ps_var_array) return ps_free_variant_array(t, (PsVarArray*)pointer);
    if (t == 256 || t == 258 || t == 8) { if (pointer) ps_release_text(pointer); }
    else if (pointer && (t == 9 || t == 13)) ps_release((PsObject*)pointer);
}
inline void PsVariant::copy_contents(const PsVariant& other) {
    uint16_t t = other.type;
    memcpy((void*)this, &other, sizeof *this);
    type = 0;
    if (t & ps_var_reference) {}
    else if (t & ps_var_array) pointer = ps_new_variant_array(t, (PsVarArray*)other.pointer, (PsVarArray*)other.pointer);
    else if (t == 256 || t == 258 || t == 8) ps_retain(pointer);
    else if (pointer) ps_add_ref((PsObject*)pointer);
    type = t;
}

inline PsVariant ps_variant_integer(int type, int64_t v) { return {(uint16_t)type, v}; }
inline PsVariant ps_variant_real(int type, double v) {
    PsVariant out((uint16_t)type, 0);
    if (type == 4) out.single = (float)v;
    else out.real = v;
    return out;
}
inline PsVariant ps_variant_currency(PsCurrency v) { return {6, __builtin_bit_cast(int64_t, v)}; }
inline PsVariant ps_variant_boolean(bool v) { return {11, v ? -1 : 0}; }
template<class T> PsVariant ps_variant_owner(int type, T value) {
    PsVariant v((uint16_t)type, 0);
    memcpy(&v.pointer, (void*)&value, sizeof v.pointer);
    new ((void*)&value) T();
    return v;
}
inline PsVariant ps_variant_text(PsStr v) { return ps_variant_owner(256, (PsStr&&)v); }
inline PsVariant ps_variant_wide(PsWide v) { return ps_variant_owner(8, (PsWide&&)v); }
inline PsVariant ps_variant_interface(PsInterface v) { return ps_variant_owner(13, (PsInterface&&)v); }
// These read the contents of the matching type.
inline const PsStr& ps_text_of(const PsVariant& v) { return *(const PsStr*)&v.pointer; }
inline const PsWide& ps_wide_of(const PsVariant& v) { return *(const PsWide*)&v.pointer; }
inline PsInterface ps_interface_of(const PsVariant& v) { return *(const PsInterface*)&v.pointer; }
inline double ps_real_of(const PsVariant& v) { return v.type == 4 ? v.single : v.real; }
inline PsCurrency ps_currency_of(const PsVariant& v) { return __builtin_bit_cast(PsCurrency, v.integer); }
// Hands over a new array of this shape.
inline PsVariant ps_variant_array(int type, const void* shape, const void* from) {
    PsVariant v;
    v.pointer = ps_new_variant_array((uint16_t)type, (const PsVarArray*)shape, (const PsVarArray*)from);
    v.type = (uint16_t)(type | ps_var_array);
    return v;
}
// An element that the program assigns to. The setter converts the value.
template<class Set> struct PsElementSetter {
    Set set;
    void operator=(const PsVariant& value) { set(value); }
};
template<class Set> PsElementSetter(Set) -> PsElementSetter<Set>;
