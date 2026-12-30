// An object has one table pointer at offset zero. A class reference is
// the table itself. The first five slots correspond to TObject below.
struct PsObject;
using PsCode = void(*)();
struct PsInterfaceSlot { PsCode direct; int slot; };
struct PsInterfaceTable {
    const char* id;
    const PsInterfaceSlot* methods;
};
struct PsVmt {
    PsVmt* parent;
    const char* name;
    long long size;
    PsObject* (*initialize)(PsVmt*);
    void (*finalize)(PsObject*);
    const PsInterfaceTable* interfaces;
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

// The managed interface value has a single owning object pointer. Each
// implementing class supplies the bindings for its declared interfaces.
// This is a private Pascal ABI, not a native COM pointer.
struct PsInterfacedObject : PsObject {
    int32_t ps_refs;
    int32_t ps_pad;
};
inline PsObject* ps_iface_new(PsVmt* c) {
    auto* obj = (PsInterfacedObject*)ps_new_instance(c);
    // A temporary interface made in the constructor must not destroy Self.
    obj->ps_refs = 1;
    return obj;
}
inline void ps_iface_after(PsObject* obj) {
    __atomic_sub_fetch(&((PsInterfacedObject*)obj)->ps_refs, 1, __ATOMIC_ACQ_REL);
}
inline int ps_add_ref(PsObject* obj) {
    return __atomic_add_fetch(&((PsInterfacedObject*)obj)->ps_refs, 1, __ATOMIC_RELAXED);
}
inline int ps_release(PsObject* obj) {
    auto* refs = &((PsInterfacedObject*)obj)->ps_refs;
    int n = __atomic_sub_fetch(refs, 1, __ATOMIC_ACQ_REL);
    if (n == 0) {
        *refs = -1;
        ps_free(obj);
    }
    return n;
}
struct PsInterface {
    PsObject* object;
    PsInterface(decltype(nullptr) = nullptr) : object(nullptr) {}
    explicit PsInterface(PsObject* obj) : object(obj) { if (object) ps_add_ref(object); }
    PsInterface(const PsInterface& other) : PsInterface(other.object) {}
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
    operator PsObject*() const { return object; }
    explicit operator uintptr_t() const { return (uintptr_t)object; }
};
// A CORBA interface is a plain reference to the object behind it.
struct PsRawInterface {
    PsObject* object;
    PsRawInterface(decltype(nullptr) = nullptr) : object(nullptr) {}
    explicit PsRawInterface(PsObject* obj) : object(obj) {}
    operator PsObject*() const { return object; }
    explicit operator uintptr_t() const { return (uintptr_t)object; }
};
// Interfaces are equal if they have the same GUID. Nearly always both sides
// come from one declaration though, and share the address of its text.
__attribute__((noinline)) inline const PsInterfaceTable* ps_find_guid(PsVmt* v, const char* id) {
    for (; v; v = v->parent)
        if (auto* i = v->interfaces)
            for (; i->id; ++i)
                if (strcmp(i->id, id) == 0) return i;
    return nullptr;
}
inline const PsInterfaceTable* ps_find_interface(PsObject* obj, const char* id) {
    if (!obj) return nullptr;
    for (auto* v = obj->vmt; v; v = v->parent)
        if (auto* i = v->interfaces)
            for (; i->id; ++i)
                if (i->id == id) return i;
    return ps_find_guid(obj->vmt, id);
}
inline bool ps_supports(PsObject* obj, const char* id) {
    return ps_find_interface(obj, id) != nullptr;
}
template<class I = PsInterface> I ps_interface(PsObject* obj, const char* id) {
    if (obj && !ps_supports(obj, id)) ps_invalid_cast();
    return I(obj);
}
inline int ps_query(PsObject* obj, const char* id, void* dest) {
    bool ok = ps_supports(obj, id);
    *(PsInterface*)dest = PsInterface(ok ? obj : nullptr);
    return ok ? 0 : (int)0x80004002u;
}
template<class F, class... A>
decltype(auto) ps_interface_call(PsObject* obj, const char* id, int slot, A&&... args) {
    auto* table = ps_find_interface(obj, id);
    if (!table) ps_invalid_cast();
    auto& entry = table->methods[slot];
    F fn = (F)(entry.slot >= 0 ? ps_method(obj, entry.slot) : entry.direct);
    return fn(obj, (A&&)args...);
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
