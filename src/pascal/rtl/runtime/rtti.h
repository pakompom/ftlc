// TValue, Rtti and FinalizeArray share storage and reflection metadata.
// Keep this descriptor immediately before the public TTypeInfo.
#ifdef PS_TVALUE
enum PsFinalize { ps_unmanaged, ps_managed, ps_custom };
struct PsValueOps {
    intptr_t size;
    void (*manage)(void*, void*, intptr_t);
    const void* extra;
};
template<PsFinalize Mode, class T> void ps_manage_value(void* dst, void* src, intptr_t count) {
    // Explicit finalization clears managed slots but leaves the storage live.
    // Releasing TValue storage also destroys C++-owned fields in Pascal files.
    if (count) {
        if constexpr (Mode == ps_custom) {
            for (intptr_t i = 0; i < count; ++i) ((T*)dst)[i].ps_finish();
        } else if constexpr (Mode == ps_managed) {
            for (intptr_t i = 0; i < count; ++i) ((T*)dst)[i].ps_clear();
        }
    } else if (!src) ::new(dst) T{};
    else if (!dst) ((T*)src)->~T();
    else if (dst != src) *(T*)dst = *(const T*)src;
}
#define PS_VALUE_TYPE(extra, mode, ...) {sizeof(__VA_ARGS__),std::is_trivially_copyable_v<__VA_ARGS__> ? nullptr : ps_manage_value<mode,__VA_ARGS__>,extra},
#define PS_EMPTY_VALUE {0,nullptr,nullptr},
inline const PsValueOps& ps_value_ops(void* info) {
    return *(const PsValueOps*)((const char*)info - sizeof(PsValueOps));
}
PS_RTL void* ps_extended_info(void* info) { return (void*)ps_value_ops(info).extra; }
PS_RTL intptr_t ps_raw_size(void* info) { return ps_value_ops(info).size; }
PS_RTL void ps_raw_copy(void* info, void* dst, void* src) {
    const auto& ops = ps_value_ops(info);
    if (ops.manage) ops.manage(dst, src, 0);
    else if (dst && src) memmove(dst, src, ops.size);
}
PS_RTL void ps_finalize_array(void* data, void* info, intptr_t count) {
    const auto& ops = ps_value_ops(info);
    if (ops.manage && count > 0) ops.manage(data, nullptr, count);
}
#else
#define PS_VALUE_TYPE(...)
#define PS_EMPTY_VALUE
#endif

// Match TypInfo's 8-byte alignment for data following the type name.
template<int Name, class Data> struct PsType {
    void* self;
#ifdef PS_TVALUE
    PsValueOps ops;
#endif
    struct { uint8_t kind, length; char name[Name]; alignas(8) Data data; } info;
};
using PsTypeCell = void* const*;
struct PsOrdinal { uint8_t type; alignas(8) int32_t low; int32_t high; PsTypeCell base; };
struct PsWideOrdinal { int64_t low, high; };
struct PsSmallData { uint16_t value; };
template<int N> struct PsEnumeration { PsOrdinal range; char names[N]; };
struct PsSetData { uint8_t type, first; int64_t size; PsTypeCell base; };
struct PsPointerData { PsTypeCell base; };
template<int N> struct PsMethodData { uint8_t kind, count; char params[N]; };
struct PsProcData { uint8_t flags, convention; PsTypeCell result; int32_t count; };
template<int N> struct PsArrayData { int64_t size, count; PsTypeCell element; uint8_t dimensions; PsTypeCell indices[N]; };
// Keep the public TTypeData offsets. The padding after VarType stores
// the offset of a typed callback following the variable-length unit name.
using PsDynChange = void(*)(void*&, void*, const intptr_t*);
struct PsDynamicHeader {
    uint64_t size;
    PsTypeCell element;
    int32_t variant;
    uint32_t change_offset;
    PsTypeCell managed;
    PsDynChange change() const { return *(const PsDynChange*)((const char*)this + change_offset); }
};
template<int N> struct PsDynamicData { PsDynamicHeader header; char unit[N]; PsDynChange change; };
using PsAttributeFactory = PsObject* (*)();
using PsPropertyAccess = void (*)(void*, void*);
struct PsDataMember {
    const char* name; // nullptr for properties, whose name is in TPropInfo
    PsTypeCell type;
    intptr_t place; // field offset or TPropInfo address
    const PsAttributeFactory* attributes;
    PsPropertyAccess read, write;
    uint8_t visibility, flags;
};
struct PsExtended {
    const PsAttributeFactory* attributes;
    const PsDataMember* members;
    intptr_t count;
};
struct PsFieldType { PsTypeCell type; int64_t offset; };
template<int N> struct PsRecordData { int32_t size, count; PsFieldType fields[N]; };
template<int N> struct PsInterfaceData { PsTypeCell base; uint8_t flags; PsGuid guid; char names[N]; };
template<int N> struct PsProperty {
    PsTypeCell type;
    intptr_t get, set, stored;
    int32_t index, initial;
    int16_t number;
    uint8_t procs, length;
    char name[N];
    uint8_t by_reference;
};
// The private calling convention byte follows the terminated property
// name. N includes the terminator, so the public fields keep their offsets.
inline bool ps_setter_by_reference(const void* property) {
    auto* bytes = (const uint8_t*)property;
    return bytes[offsetof(PsProperty<1>, by_reference) + bytes[offsetof(PsProperty<1>, length)]];
}
// FPC exposes a count followed by name and code pointers. The x86-64
// table is packed, while AArch64 aligns pointers after the count.
#if defined(__x86_64__)
#pragma pack(push,1)
#endif
struct PsPublished { const char* name; intptr_t place; };
struct alignas(alignof(PsPublished)) PsPublishedHeader { uint32_t count; };
template<int N> struct PsPublishedTable : PsPublishedHeader { PsPublished items[N]; };
#if defined(__x86_64__)
#pragma pack(pop)
#endif
struct PsClassHeader {
    PsVmt* type;
    PsTypeCell base;
    const void* const* properties;
    const PsPublishedHeader *methods, *fields;
    int32_t own;
    int16_t reserved, count;
};
template<int N> struct PsClassData { PsClassHeader head; char unit[N]; };

inline char* ps_type_data(void* info) {
    return (char*)(((uintptr_t)info + 3 + ((uint8_t*)info)[1] + 7) & -(uintptr_t)8);
}
template<class T> void ps_dynarray_change(void*& raw, void* src, const intptr_t* length) {
    // Transfer the slot into a typed handle for normal element lifetime and COW.
    PsDyn<T> value;
    value.ptr = (T*)raw;
    raw = nullptr;
    if (length) value.resize(*length);
    else value = PsDyn<T>(src);
    raw = value.ptr;
    value.ptr = nullptr;
}
inline intptr_t ps_dynarray_size(void* a) { return a ? ((PsDynHeader*)a)[-1].high + 1 : 0; }
template<class T, class N> inline T& ps_checked_dynamic_at(T* a, N i) {
    return a[ps_checked_index(i, 0, ps_dynarray_size(a) - 1)];
}
inline intptr_t ps_dynarray_ref_count(void* a) {
    return a ? __atomic_load_n(&((PsDynHeader*)a)[-1].refs, __ATOMIC_RELAXED) : 0;
}
inline PsDynamicHeader* ps_dynarray_info(void* info) {
    if (!info || *(uint8_t*)info != 21) ps_range_error();
    return (PsDynamicHeader*)ps_type_data(info);
}
inline void ps_dynarray_assign(void*& dest, void* src, void* info) {
    if (dest != src) ps_dynarray_info(info)->change()(dest, src, nullptr);
}
inline void ps_dynarray_clear(void*& dest, void* info) { ps_dynarray_assign(dest, nullptr, info); }
PS_RTL void ps_dynarray_set_length(void*& dest, void* info, intptr_t dims, const intptr_t* lengths) {
    if (!lengths || dims <= 0 || *lengths < 0) ps_range_error();
    auto* data = ps_dynarray_info(info);
    data->change()(dest, nullptr, lengths);
    if (dims == 1) return;
    if (!data->element) ps_range_error();
    for (intptr_t i = 0; i < *lengths; ++i)
        ps_dynarray_set_length(((void**)dest)[i], *data->element, dims - 1, lengths + 1);
}
// Build minimal RTTI on demand. The VMT stores the unit name after the class name.
PS_RTL void* ps_class_info(PsVmt* c) {
    if (!c) return nullptr;
    if (void* known = __atomic_load_n(&c->info, __ATOMIC_ACQUIRE)) return known;
    size_t length = strlen(c->name);
    const char* unit = c->name + length + 1;
    size_t size = (3 + length + 7) / 8 * 8 + sizeof(PsClassHeader) + strlen(unit) + 2;
#ifdef PS_TVALUE
    auto* block = (PsValueOps*)calloc(1, size + sizeof(PsValueOps));
    block->size = sizeof(void*);
    auto* made = (uint8_t*)(block + 1);
#else
    auto* block = (uint8_t*)calloc(1, size);
    auto* made = block;
#endif
    made[0] = 15;
    made[1] = (uint8_t)length;
    memcpy(made + 2, c->name, length);
    auto* data = (PsClassHeader*)ps_type_data(made);
    data->type = c;
    data->base = c->parent ? &c->parent->info : nullptr;
    char* text = (char*)(data + 1);
    text[0] = (char)strlen(unit);
    memcpy(text + 1, unit, strlen(unit));
    void* known = nullptr;
    if (__atomic_compare_exchange_n(&c->info, &known, (void*)made, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return made;
    free(block);
    return known;
}
PS_RTL bool ps_same_name(const char* a, const PsStr& b) {
    intptr_t i = 0;
    while (a[i] && i < b.size() && ps_upcase(a[i]) == ps_upcase(b[i])) ++i;
    return !a[i] && i == b.size();
}
PS_RTL PsStr ps_unit_name(PsVmt* c) { return PsStr(c->name + strlen(c->name) + 1); }
template<class T> void* ps_method_table(T* vmt) {
    auto* c = (PsVmt*)vmt;
    return c->info ? (void*)((PsClassHeader*)ps_type_data(c->info))->methods : nullptr;
}
PS_RTL const PsPublished* ps_find_published(PsVmt* c, const PsPublishedHeader* PsClassHeader::* list, const PsStr& name, const void* place) {
    for (; c; c = c->parent) {
        auto* table = c->info ? ((PsClassHeader*)ps_type_data(c->info))->*list : nullptr;
        if (!table) continue;
        auto* item = (const PsPublished*)(table + 1);
        for (uint32_t i = 0; i < table->count; ++i, ++item)
            if (place ? item->place == (intptr_t)place : ps_same_name(item->name + 1, name)) return item;
    }
    return nullptr;
}
template<class S> void* ps_method_address(PsVmt* c, const S& name) {
    auto* item = ps_find_published(c, &PsClassHeader::methods, PsStr(name), nullptr);
    return item ? (void*)item->place : nullptr;
}
PS_RTL PsStr ps_method_name(PsVmt* c, const void* code) {
    auto* item = code ? ps_find_published(c, &PsClassHeader::methods, PsStr(), code) : nullptr;
    return item ? PsStr(item->name + 1) : PsStr();
}
template<class S> void* ps_field_address(PsObject* obj, const S& name) {
    auto* item = obj ? ps_find_published(obj->vmt, &PsClassHeader::fields, PsStr(name), nullptr) : nullptr;
    return item ? (char*)obj + item->place : nullptr;
}
inline void* ps_virtual_code(PsObject* obj, intptr_t slot) { return (void*)ps_method(obj, (int)slot); }
