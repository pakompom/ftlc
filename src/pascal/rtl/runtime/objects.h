// An object has one table pointer at offset zero. A class reference is
// the table itself. The first five slots correspond to TObject below.
struct PsObject;
using PsCode = void(*)();
struct PsInterfaceSlot { PsCode direct; int slot; };
// TGUID. An interface without one is only the same as itself, and a CORBA
// interface goes by its text.
struct PsGuid { unsigned char bytes[16]; };
struct PsInterfaceId {
    PsGuid guid;
    const char* text;
};
struct PsInterfaceTable {
    const PsInterfaceId* id;
    const PsInterfaceSlot* methods;
    // Stores the interface that a property supplies instead of methods.
    void (*supply)(PsObject*, void*);
    bool listed; // or just an ancestor of a listed one
};
struct PsVmt {
    PsVmt* parent;
    const char* name;
    long long size;
    PsObject* (*initialize)(PsVmt*);
    void (*finalize)(PsObject*);
    const PsInterfaceTable* interfaces;
    // The class's own QueryInterface, _AddRef and _Release.
    const PsInterfaceSlot* counting;
    void* info; // see rtti.h, nullptr if the name says it all
    unsigned id, count;
    // Pointers to the virtual methods follow the header.
    PsCode* slots() { return (PsCode*)(this + 1); }
};
template<int N> struct PsClass : PsVmt { PsCode methods[N]; };
struct PsObject { PsVmt* vmt; };

// A record method can be invoked on a variable, a const parameter, or a
// temporary returned by a function. Keep that receiver alive for the call.
template<class T> T* ps_record_self(const T& value) { return const_cast<T*>(&value); }

inline PsVmt* ps_class(PsObject* obj) { return obj->vmt; }
inline PsVmt* ps_class_type(PsVmt* c) { return c; }
inline PsVmt* ps_class_parent(PsVmt* c) { return c->parent; }
inline PsStr ps_class_name(PsVmt* c) { return PsStr(c->name); }
inline long long ps_instance_size(PsVmt* c) { return c->size; }
#define PS_UNNUMBERED (~0u)
#if defined(PS_DYNAMIC_CLASSES)
// A specialization made by a routine body has no number of its own.
inline bool ps_inherits(PsVmt* c, PsVmt* parent) {
    if (!parent) return false;
    while (c && c != parent && c->id == PS_UNNUMBERED) c = c->parent;
    return c && (c == parent || c->id - parent->id < parent->count);
}
#else
inline bool ps_inherits(PsVmt* c, PsVmt* parent) {
    return c && parent && c->id - parent->id < parent->count;
}
#endif
inline bool ps_is(PsObject* obj, PsVmt* c) { return obj && ps_inherits(obj->vmt, c); }
inline bool ps_exact_class(PsObject* obj, PsVmt* c) { return obj && obj->vmt == c; }
inline bool ps_is(PsObject* obj, unsigned first, unsigned count) {
    PsVmt* c = obj ? obj->vmt : nullptr;
#if defined(PS_DYNAMIC_CLASSES)
    while (c && c->id == PS_UNNUMBERED) c = c->parent;
#endif
    return c && c->id - first < count;
}

template<class T> PsObject* ps_initialize(PsVmt* c) {
    // Pascal instance memory is cleared in its entirety, including padding.
    void* memory = ps_calloc(1, sizeof(T));
    if (!memory) throw std::bad_alloc();
    auto* p = ::new(memory) T;
    p->vmt = c;
    return p;
}
template<class T> void ps_finalize(PsObject* p) {
    ((T*)p)->~T();
    ps_dealloc(p);
}

inline PsObject* ps_new_instance(PsVmt* c) { return c->initialize(c); }
inline void ps_free_instance(PsObject* p) { p->vmt->finalize(p); }
inline void ps_object_create(PsObject*) {}
inline void ps_object_destroy(PsObject*) {}
inline void ps_after_construction(PsObject*) {}
inline void ps_before_destruction(PsObject*) {}

// Only the outer constructor allocates and only the outer destructor
// releases storage. An inherited call invokes its method body directly.
using PsLife = void(*)(PsObject*);
using PsAllocator = PsObject*(*)(PsVmt*);
inline void ps_destroy(PsObject* p, bool constructed) {
    auto* slots = p->vmt->slots();
    if (constructed) ((PsLife)slots[4])(p);
    // FreeInstance runs on normal destructor return. A failed destructor
    // leaves the caller responsible for the still-allocated instance.
    ((PsLife)slots[0])(p);
    ((PsLife)slots[2])(p);
}
inline void ps_free(PsObject* p) { if (p) ps_destroy(p, true); }

struct PsException {
    PsObject* object;
    void* address;
    // Capture the raise site even when optimization is enabled.
    __attribute__((noinline)) explicit PsException(PsObject* p)
        : object(p), address(__builtin_return_address(0)) {}
    PsException(const PsException&) = delete;
    ~PsException() { ps_free(object); }
};
#if defined(PS_IMPORT_RUNTIME) && PS_IMPORT_RUNTIME
extern thread_local PsException* ps_except_active;
#else
thread_local PsException* ps_except_active = nullptr;
#endif
struct PsExceptionScope {
    PsException* prev;
    explicit PsExceptionScope(PsException& e) : prev(ps_except_active) { ps_except_active = &e; }
    explicit PsExceptionScope(PsException* e) : prev(ps_except_active) { if (e) ps_except_active = e; }
    ~PsExceptionScope() { ps_except_active = prev; }
};
[[noreturn]] void ps_invalid_cast();
[[noreturn]] void ps_abstract_error();
inline PsObject* ps_as(PsObject* obj, PsVmt* c) {
    if (obj && !ps_is(obj, c)) ps_invalid_cast();
    return obj;
}
// Abstract slots hold a routine that raises, so a call needs no test.
inline PsCode ps_method(PsVmt* cls, int slot) { return cls->slots()[slot]; }
template<class T> PsVmt* ps_table(T* p) { return p->vmt; }
inline PsVmt* ps_table(PsVmt* c) { return c; }
inline PsCode ps_method(PsObject* p, int slot) { return ps_method(p->vmt, slot); }

inline PsCode ps_slot_code(PsObject* obj, const PsInterfaceSlot& entry) {
    return entry.slot >= 0 ? ps_method(obj, entry.slot) : entry.direct;
}

// The managed interface value has a single owning object pointer. Each
// implementing class supplies the bindings for its declared interfaces.
// This is a private Pascal ABI, not a native COM pointer.
// TInterfacedObject declares the count as its first field.
struct PsCounted : PsObject { int32_t refs; };
inline PsObject* ps_iface_new(PsVmt* c) {
    auto* obj = (PsCounted*)ps_new_instance(c);
    // A temporary interface made in the constructor must not destroy Self.
    obj->refs = 1;
    return obj;
}
inline void ps_iface_after(PsObject* obj) {
    __atomic_sub_fetch(&((PsCounted*)obj)->refs, 1, __ATOMIC_ACQ_REL);
}
inline int ps_count_up(PsObject* obj) {
    return __atomic_add_fetch(&((PsCounted*)obj)->refs, 1, __ATOMIC_RELAXED);
}
inline int ps_count_down(PsObject* obj) {
    auto* refs = &((PsCounted*)obj)->refs;
    int n = __atomic_sub_fetch(refs, 1, __ATOMIC_ACQ_REL);
    if (n == 0) {
        *refs = -1;
        ps_free(obj);
    }
    return n;
}
__attribute__((noinline)) inline int ps_count_custom(PsObject* obj, const PsInterfaceSlot& entry) {
    return ((int (*)(PsObject*))ps_slot_code(obj, entry))(obj);
}
inline int ps_add_ref(PsObject* obj) {
    auto* own = obj->vmt->counting;
    return __builtin_expect(own != nullptr, 0) ? ps_count_custom(obj, own[1]) : ps_count_up(obj);
}
inline int ps_release(PsObject* obj) {
    auto* own = obj->vmt->counting;
    return __builtin_expect(own != nullptr, 0) ? ps_count_custom(obj, own[2]) : ps_count_down(obj);
}
struct PsInterface {
    PsObject* object;
    PsInterface(decltype(nullptr) = nullptr) : object(nullptr) {}
    explicit PsInterface(PsObject* obj) : object(obj) { if (object) ps_add_ref(object); }
    PsInterface(const PsInterface& other) : PsInterface(other.object) {}
    PsInterface(PsInterface&& other) : object(other.object) { other.object = nullptr; }
    void ps_clear() {
        PsObject* old = object;
        object = nullptr;
        if (old) ps_release(old);
    }
    ~PsInterface() { ps_clear(); }
    PsInterface& operator=(const PsInterface& other) {
        PsObject* old = object;
        object = other.object;
        if (object) ps_add_ref(object);
        if (old) ps_release(old);
        return *this;
    }
    PsInterface& operator=(PsInterface&& other) {
        PsObject* old = object;
        object = other.object;
        other.object = nullptr;
        if (old) ps_release(old);
        return *this;
    }
    operator PsObject*() const { return object; }
    explicit operator uintptr_t() const { return (uintptr_t)object; }
};
// Keeps the result of an expression until the routine returns. An object that
// does not count references can be freed by hand before that, so remember how
// to release it.
struct PsHeld {
    PsInterface value;
    int (*release)(PsObject*) = nullptr;
    void clear() {
        PsObject* old = value.object;
        value.object = nullptr;
        if (!old) return;
        if (__builtin_expect(release != nullptr, 0)) release(old);
        else ps_count_down(old);
    }
    ~PsHeld() { clear(); }
};
inline const PsInterface& ps_hold(PsHeld& slot, PsInterface&& next) {
    PsObject* obj = next.object;
    next.object = nullptr;
    slot.clear();
    slot.value.object = obj;
    auto* own = obj ? obj->vmt->counting : nullptr;
    slot.release = __builtin_expect(own != nullptr, 0) ? (int (*)(PsObject*))ps_slot_code(obj, own[2]) : nullptr;
    return slot.value;
}
// A CORBA interface is a plain reference to the object behind it.
struct PsRawInterface {
    PsObject* object;
    PsRawInterface(decltype(nullptr) = nullptr) : object(nullptr) {}
    explicit PsRawInterface(PsObject* obj) : object(obj) {}
    operator PsObject*() const { return object; }
    explicit operator uintptr_t() const { return (uintptr_t)object; }
};
inline bool ps_same_guid(const void* a, const void* b) { return memcmp(a, b, sizeof(PsGuid)) == 0; }
inline bool ps_no_guid(const PsGuid& id) {
    static constexpr PsGuid none{};
    return ps_same_guid(&id, &none);
}
// Interfaces are equal if they have the same GUID. Nearly always both sides
// come from one declaration though, and share its address.
__attribute__((noinline)) inline const PsInterfaceTable* ps_find_equal(PsVmt* v, const PsInterfaceId* id) {
    for (bool raw = ps_no_guid(id->guid); v; v = v->parent)
        if (auto* i = v->interfaces)
            for (; i->id; ++i)
                if (raw ? strcmp(i->id->text, id->text) == 0 : ps_same_guid(&i->id->guid, &id->guid)) return i;
    return nullptr;
}
inline const PsInterfaceTable* ps_find_interface(PsObject* obj, const PsInterfaceId* id) {
    if (!obj) return nullptr;
    for (auto* v = obj->vmt; v; v = v->parent)
        if (auto* i = v->interfaces)
            for (; i->id; ++i)
                if (i->id == id) return i;
    return ps_find_equal(obj->vmt, id);
}
inline bool ps_supports(PsObject* obj, const PsInterfaceId* id) {
    auto* table = ps_find_interface(obj, id);
    return table && table->listed;
}
template<class I> I ps_interface(PsObject* obj, const PsInterfaceId* id) {
    if (!obj) return {};
    auto* table = ps_find_interface(obj, id);
    if (!table) ps_invalid_cast();
    if (!table->supply) return I(obj);
    I out;
    table->supply(obj, &out);
    return out;
}
template<class Test> const PsInterfaceTable* ps_find_listed(PsVmt* v, Test test) {
    for (; v; v = v->parent)
        if (auto* i = v->interfaces)
            for (; i->id; ++i)
                if (i->listed && test(*i->id)) return i;
    return nullptr;
}
template<class G> const PsInterfaceTable* ps_find_guid(PsVmt* v, const G& id) {
    static_assert(sizeof(G) == sizeof(PsGuid));
    if (ps_no_guid((const PsGuid&)id)) return nullptr;
    return ps_find_listed(v, [&](const PsInterfaceId& i) { return ps_same_guid(&i.guid, &id); });
}
template<class S> const PsInterfaceTable* ps_find_named(PsVmt* v, const S& text) {
    PsStr name(text);
    return ps_find_listed(v, [&](const PsInterfaceId& i) { return name == PsStr(i.text); });
}
template<class G> bool ps_class_has_guid(PsVmt* v, const G& id) { return ps_find_guid(v, id) != nullptr; }
template<class S> bool ps_class_has_name(PsVmt* v, const S& text) { return ps_find_named(v, text) != nullptr; }
template<class G> int ps_query_interface(PsObject* obj, const G& id, void* dest) {
    auto* i = ps_find_guid(obj->vmt, id);
    *(PsInterface*)dest = i ? ps_interface<PsInterface>(obj, i->id) : PsInterface();
    return i ? 0 : (int)0x80004002u;
}
template<class G> bool ps_get_interface(PsObject* obj, const G& id, void* dest) {
    return ps_query_interface(obj, id, dest) == 0;
}
// Leaves the reference uncounted.
template<class G> bool ps_get_interface_weak(PsObject* obj, const G& id, void* dest) {
    auto* i = ps_find_guid(obj->vmt, id);
    *(PsRawInterface*)dest = i ? PsRawInterface(ps_interface<PsInterface>(obj, i->id).object) : PsRawInterface();
    return i != nullptr;
}
template<class S> bool ps_get_interface_by_text(PsObject* obj, const S& text, void* dest) {
    auto* i = ps_find_named(obj->vmt, text);
    if (i && !ps_no_guid(i->id->guid)) *(PsInterface*)dest = ps_interface<PsInterface>(obj, i->id);
    else *(PsRawInterface*)dest = i ? ps_interface<PsRawInterface>(obj, i->id) : PsRawInterface();
    return i != nullptr;
}
// "as" and casts from another interface ask the object, which can have a
// QueryInterface of its own.
template<class I> I ps_other_interface(PsObject* obj, const PsInterfaceId* id) {
    if (!obj) return {};
    if constexpr (std::is_same_v<I, PsInterface>)
        if (auto* own = obj->vmt->counting) {
            I out;
            auto query = (int (*)(PsObject*, const PsGuid&, void*))ps_slot_code(obj, own[0]);
            if (query(obj, id->guid, &out) < 0) ps_invalid_cast();
            return out;
        }
    if (!ps_supports(obj, id)) ps_invalid_cast();
    return ps_interface<I>(obj, id);
}
// A class that lists IInterface has its own way to answer for its objects too.
template<class I> I ps_class_interface(PsObject* obj, const PsInterfaceId* id) {
    static constexpr PsInterfaceId base{{{0,0,0,0,0,0,0,0,0xc0,0,0,0,0,0,0,0x46}},nullptr};
    if (obj && obj->vmt->counting && ps_supports(obj, &base)) return ps_other_interface<I>(obj, id);
    if (obj && !ps_supports(obj, id)) ps_invalid_cast();
    return ps_interface<I>(obj, id);
}
inline PsCode ps_interface_code(PsObject* obj, const PsInterfaceId* id, int slot) {
    auto* table = ps_find_interface(obj, id);
    if (!table) ps_invalid_cast();
    return ps_slot_code(obj, table->methods[slot]);
}
template<class F, class... A>
decltype(auto) ps_interface_call(PsObject* obj, const PsInterfaceId* id, int slot, A&&... args) {
    return ((F)ps_interface_code(obj, id, slot))(obj, (A&&)args...);
}

// A destructor that raises replaces the exception that stopped the
// construction. That is only possible once a handler has caught it.
[[noreturn]] __attribute__((noinline, cold)) inline void ps_abandon(PsObject* p, bool constructed) {
    ps_destroy(p, constructed);
    throw;
}
template<class... P> __attribute__((noinline))
PsObject* ps_construct(PsVmt* cls, void (*fn)(PsObject*, P...), int slot, P... args) {
    auto* p = ((PsAllocator)ps_method(cls, 1))(cls);
    bool constructed = false;
    try {
        if (slot >= 0) fn = (void(*)(PsObject*, P...))ps_method(cls, slot);
        fn(p, std::forward<P>(args)...);
        // AfterConstruction may raise, but its object is fully constructed
        // and must receive BeforeDestruction during unwinding.
        constructed = true;
        ((PsLife)ps_method(p, 3))(p);
    } catch (...) { ps_abandon(p, constructed); }
    return p;
}
template<class F, class T, class... A> decltype(auto) ps_virtual(T* p, int slot, A&&... args) {
    F fn = (F)ps_method(ps_table(p), slot);
    return fn(p, (A&&)args...);
}
// An old-style object holds its table wherever its first virtual method,
// constructor or destructor was declared.
template<class T, class F, class... A> void ps_object_init(T& p, PsVmt* cls, F fn, A&&... args) {
    p.vmt = cls;
    fn(&p, (A&&)args...);
}

template<class F> struct PsMethod {
    F code;
    void* data;
    PsMethod(decltype(nullptr) = nullptr) : code(nullptr), data(nullptr) {}
    PsMethod(PsCode c, void* p) : code((F)c), data(p) {}
    template<class G> explicit PsMethod(const PsMethod<G>& m) : code((F)(PsCode)m.code), data(m.data) {}
    bool operator==(const PsMethod& x) const { return code == x.code && data == x.data; }
    bool operator==(decltype(nullptr)) const { return code == nullptr; }
    explicit operator bool() const { return code != nullptr; }
    explicit operator uintptr_t() const { return (uintptr_t)code; }
    template<class... A> decltype(auto) operator()(A&&... args) const {
        return code(data, (A&&)args...);
    }
};

// Storage of a call that its closures share by reference.
template<class T> struct PsBox {
    T* cell;
    explicit PsBox(T* p) : cell(p) {}
    PsBox(const PsBox& x) : cell(x.cell) { __atomic_fetch_add(&cell->ps_refs, 1, __ATOMIC_RELAXED); }
    PsBox& operator=(const PsBox&) = delete;
    ~PsBox() { if (__atomic_fetch_sub(&cell->ps_refs, 1, __ATOMIC_ACQ_REL) == 1) delete cell; }
    T* operator->() const { return cell; }
};

template<class R, class... A> struct PsClosure {
    R (*enter)(PsClosure*, A...);
    void (*destroy)(PsClosure*);
    int refs = 1;
};

// "reference to function": one counted pointer to a closure. A routine or
// method pointer converts through a closure that stores it.
template<class R, class... A> struct PsReference {
    using Closure = PsClosure<R, A...>;
    Closure* target = nullptr;
    template<class F> struct Bound : Closure { F code; };
    template<class F> static Closure* bind(F code) {
        if (!code) return nullptr;
        return new Bound<F>{{[](Closure* c, A... a) -> R { return ((Bound<F>*)c)->code(a...); },
                             [](Closure* c) { delete (Bound<F>*)c; }}, code};
    }
    PsReference(decltype(nullptr) = nullptr) {}
    explicit PsReference(Closure* c) : target(c) {}
    explicit PsReference(R (*code)(A...)) : target(bind(code)) {}
    explicit PsReference(const PsMethod<R(*)(void*, A...)>& code) : target(bind(code)) {}
    PsReference(const PsReference& x) : target(x.target) {
        if (target) __atomic_fetch_add(&target->refs, 1, __ATOMIC_RELAXED);
    }
    void ps_clear() {
        Closure* old = target;
        target = nullptr;
        if (old && __atomic_fetch_sub(&old->refs, 1, __ATOMIC_ACQ_REL) == 1) old->destroy(old);
    }
    ~PsReference() { ps_clear(); }
    PsReference& operator=(const PsReference& x) {
        PsReference copy(x);
        Closure* old = target;
        target = copy.target;
        copy.target = old;
        return *this;
    }
    bool operator==(const PsReference& x) const { return target == x.target; }
    bool operator==(decltype(nullptr)) const { return !target; }
    explicit operator bool() const { return target != nullptr; }
    explicit operator uintptr_t() const { return (uintptr_t)target; }
    R operator()(A... a) const {
        // The callee can replace the variable that holds its own closure.
        PsReference keep(*this);
        return target->enter(target, a...);
    }
};
