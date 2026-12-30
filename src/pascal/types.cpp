// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

void Compiler::setup_objects() {
    Type* obj = b.object = type(Kind::Class, synthetic("TObject"));
    obj->name = "tobject";
    obj->tag = "PsObject";
    obj->cpp = "PsObject*";
    obj->members = scope(&system);
    obj->members->owner = obj;
    obj->bytes = 8;
    b.metaclass = meta(obj);
    define(&system, obj->at, Role::Type, obj);
    define(&system, synthetic("TClass"), Role::Type, b.metaclass);
    Type* method = type(Kind::Record, synthetic("TMethod"));
    method->members = scope(&system);
    method->members->owner = method;
    for (auto name : {"Code", "Data"})
        method->fields.push_back(define(method->members, synthetic(name), Role::Field, b.ptr));
    define(&system, method->at, Role::Type, method);

    Type* owner = obj;
    auto add = [&](String name, String cpp, Type* result, bool is_class, bool virt, Type* arg = nullptr) {
        auto* r = routine(synthetic(name));
        r->name = fold(name);
        r->owner = owner;
        r->result = result;
        r->class_method = is_class;
        r->is_virtual = virt;
        r->constructor = name == "Create";
        r->destructor = name == "Destroy";
        r->external = true;
        r->external_name = cpp;
        if (arg) r->params.push_back({synthetic("AClass"), "aclass", arg});
        r->cpp = cpp;
        r = declare(owner->members, r, true);
        r->cpp = cpp;
        return r;
    };
    // The runtime invokes these five virtual slots around construction and destruction.
    add("Destroy", "ps_object_destroy", b.nothing, false, true);
    add("NewInstance", "ps_new_instance", obj, true, true);
    add("FreeInstance", "ps_free_instance", b.nothing, false, true);
    add("AfterConstruction", "ps_after_construction", b.nothing, false, true);
    add("BeforeDestruction", "ps_before_destruction", b.nothing, false, true);
    add("Create", "ps_object_create", b.nothing, false, false);
    add("Free", "ps_free", b.nothing, false, false);
    add("ClassName", "ps_class_name", b.str, true, false);
    add("ClassType", "ps_class_type", b.metaclass, true, false);
    add("ClassParent", "ps_class_parent", b.metaclass, true, false);
    add("InstanceSize", "ps_instance_size", b.i64, true, false);
    add("InheritsFrom", "ps_inherits", b.boolean, true, false, b.metaclass);

    Type* iface = type(Kind::Interface, synthetic("IInterface"));
    iface->guid = "{00000000-0000-0000-c000-000000000046}";
    iface->members = scope(&system);
    iface->members->owner = iface;
    define(&system, iface->at, Role::Type, iface);
    define(&system, synthetic("IUnknown"), Role::Type, iface);

    Type* impl = type(Kind::Class, synthetic("TInterfacedObject"));
    impl->tag = "PsInterfacedObject";
    impl->cpp = "PsInterfacedObject*";
    impl->base = obj;
    impl->members = scope(&system);
    impl->members->owner = impl;
    impl->interfaces.push_back(iface);
    define(&system, impl->at, Role::Type, impl);
    define(&system, synthetic("TInterfacedClass"), Role::Type, meta(impl));
    auto* refs = define(impl->members, synthetic("FRefCount"), Role::Field, b.i32);
    refs->cpp = "ps_refs";
    impl->fields.push_back(refs);
    define(impl->members, synthetic("RefCount"), Role::Property, b.i32)->reader = {impl, {refs}};
    for (auto* t : {iface, impl}) {
        owner = t;
        auto* query = add("QueryInterface", "ps_query", b.i32, false, false);
        query->params = {{synthetic("IID"), "iid", b.pchar}, {synthetic("Obj"), "obj", b.untyped, Pass::Out}};
        add("_AddRef", "ps_add_ref", b.i32, false, false);
        add("_Release", "ps_release", b.i32, false, false);
    }
    add("NewInstance", "ps_iface_new", obj, true, true)->is_override = true;
    add("AfterConstruction", "ps_iface_after", b.nothing, false, true)->is_override = true;
}

void Compiler::setup_platform() {
    Type* heap = type(Kind::Record, synthetic("TFPCHeapStatus"));
    heap->members = scope(&system);
    heap->members->owner = heap;
    for (auto* name : {"MaxHeapSize", "MaxHeapUsed", "CurrHeapSize", "CurrHeapUsed", "CurrHeapFree"})
        heap->fields.push_back(define(heap->members, synthetic(name), Role::Field, b.u64));
    define(&system, heap->at, Role::Type, heap);
}

namespace objects {

// The methods follow the class header, one load away from the object.
static String class_table(const Type* t) {
    return "PsClass<" + std::to_string(max<usize>(1, t->slots.size())) + "> " + t->tag + "_vmt";
}

struct Layout {
    i64 size = 0;
    int align = 1;
    i64 rounded() const {
        if (size > INT64_MAX - (align - 1)) fatal("record type is too large");
        return (size + align - 1) & -i64(align);
    }
    void append(Layout f, int limit) {
        int a = min(f.align, limit);
        align = max(align, a);
        if (size > INT64_MAX - (a - 1) || ((size + a - 1) & -i64(a)) > INT64_MAX - f.size)
            fatal("record type is too large");
        size = ((size + a - 1) & -i64(a)) + f.size;
    }
};

static Layout layout(Type*, int, bool);

// The arm directly inside an enclosing one that leads to a nested arm.
static int outer_arm(Type* t, int arm, int enclosing) {
    while (arm >= 0 && t->arms[arm] != enclosing) arm = t->arms[arm];
    return arm;
}

// Fields are stored in declaration order. A variant part always ends its
// record or arm, so the fields of nested arms are contiguous.
static Layout arm_fields(Type* t, usize& i, int arm, Layout main, int depth, bool delphi) {
    int limit = t->packed ? 1 : t->alignment ? t->alignment : 8;
    Layout variants;
    while (i < t->fields.size()) {
        auto* field = t->fields[i];
        if (field->variant == arm) {
            main.append(layout(field->type, depth + 1, delphi), limit);
            ++i;
            continue;
        }
        int inner = outer_arm(t, field->variant, arm);
        if (inner < 0) break;
        Layout part = arm_fields(t, i, inner, {}, depth, delphi);
        variants.size = max(variants.size, part.rounded());
        variants.align = max(variants.align, part.align);
    }
    if (variants.size) main.append({variants.rounded(), variants.align}, limit);
    return main;
}

static Layout fields(Type* t, int depth, bool delphi) {
    Layout main;
    if (t->base) main = fields(t->base, depth + 1, delphi);
    else if (t->kind == Kind::Class) main = delphi ? Layout{4, 4} : Layout{8, 8};
    main.size = main.rounded();
    usize i = 0;
    return arm_fields(t, i, -1, main, depth, delphi);
}

static Layout layout(Type* t, int depth, bool delphi) {
    if (depth > 256) {
        if (t->at) error(*t->at, "recursive type requires a pointer");
        fatal("recursive type requires a pointer");
    }
    int word = delphi ? 4 : 8;
    if (delphi) {
        // Delphi 2007 computes index scaling from the source representation.
        // Set padding on the target must not feed back into that calculation.
        if (t->extended) return {10, 8};
        if (t->kind == Kind::Set) {
            i64 bytes = t->high / 8 - t->low / 8 + 1;
            return {bytes == 3 ? 4 : bytes, 1};
        }
    }
    switch (t->kind) {
        case Kind::Class: case Kind::Interface: case Kind::String: case Kind::ClassRef: case Kind::Helper:
        case Kind::Pointer: case Kind::Nil: case Kind::Dynamic: return {word, word};
        case Kind::Proc: return {t->of_object || t->nested ? 2 * word : word, word};
        case Kind::Open: return {2 * word, word};
        case Kind::ShortString: return {t->bytes, 1};
        case Kind::Set: return {t->bytes, t->bytes >= 5 ? 8 : int(t->bytes)};
        case Kind::Array: {
            Layout item = layout(t->base, depth + 1, delphi);
            u64 n = u64(t->high) - u64(t->low) + 1;
            // Pointer targets may describe the full addressable range of a
            // table, even if the program allocates just its first few entries.
            if (n == 0 || n > u64(INT64_MAX / max<i64>(item.size, 1))) {
                if (t->at) error(*t->at, "array type is too large");
                fatal("array type is too large");
            }
            return {item.size * i64(n), item.align};
        }
        case Kind::Record: {
            Layout record = fields(t, depth + 1, delphi);
            return {record.rounded(), record.align};
        }
        default: return {t->bytes, max(1, int(min<i64>(t->bytes, 8)))};
    }
}

static bool overrides(Routine* r, Routine* parent) {
    return r->name == parent->name && r->class_method == parent->class_method &&
           r->constructor == parent->constructor && r->destructor == parent->destructor &&
           same_storage(r->result, parent->result) && matching(r->params, parent->params);
}

static void prepare_class(Type* t) {
    if (!t->slots.empty()) return;
    if (t->base) {
        if (t->base->kind != t->kind) error(*t->at, "expected a parent class");
        prepare_class(t->base);
        t->slots = t->base->slots;
    }
    for (Routine* method : t->methods) {
        if (!method->is_virtual) continue;
        // An object overrides a virtual method by redeclaring it.
        if (method->is_override || t->object_type) {
            for (auto i = t->slots.size(); i;) {
                Routine* parent = t->slots[--i];
                if (!overrides(method, parent) || !t->members->accessible(parent->sym, t)) continue;
                if (method->convention == Convention::Default && method->sym->at->mode.delphi)
                    method->convention = parent->convention;
                if (procedure_abi(method->convention) != procedure_abi(parent->convention))
                    error(*method->at, "calling convention differs from overridden method", parent->at, "parent method");
                method->slot = int(i);
                t->slots[i] = method;
                break;
            }
            if (method->slot >= 0) continue;
            if (method->is_override) error(*method->at, "no matching virtual method to override '" + method->name + "'");
        }
        method->slot = int(t->slots.size());
        t->slots.push_back(method);
    }
}


static String interface_tables(Compiler& c, Type* t, const String& linkage) {
    if (t->interfaces.empty()) return {};
    String tables;
    String entries;
    UnorderedSet<Type*> seen;
    bool counted = false;
    for (Type* parent = t; parent; parent = parent->base)
        if (parent->tag == "PsInterfacedObject") counted = true;
    if (!counted && std::ranges::any_of(t->interfaces, [](Type* i) { return !i->raw_interface; }))
        error(*t->at, "managed interfaces require a TInterfacedObject ancestor");
    for (auto* iface : t->interfaces) {
        for (auto* i = iface; i && seen.insert(i).second; i = i->base) {
            if (i->kind != Kind::Interface) error(*t->at, "expected an interface");
            String table = t->tag + "_as_" + i->tag;
            tables += linkage + "PsInterfaceSlot " + table + "[] = {";
            for (auto* method : i->methods) {
                Routine* impl = nullptr;
                for (auto* s = t->member(method->name); s; s = s->overload) {
                    if (s->routine && overrides(method, s->routine)) {
                        impl = s->routine;
                        break;
                    }
                }
                if (!impl) error(*t->at, "missing interface method '" + method->name + "'");
                // A method can be called solely through this table. Its
                // inline definition must be visible to the metadata owner.
                if (impl->slot < 0) c.reference(impl);
                String direct = impl->slot >= 0 ? "nullptr" : "(PsCode)&" + impl->cpp;
                tables += "{" + direct + "," + std::to_string(impl->slot) + "},";
            }
            if (i->methods.empty()) tables += "{nullptr,-1}";
            tables += "};\n";
            entries += "{" + i->interface_id() + "," + table + "},";
        }
    }
    return tables + linkage + "PsInterfaceTable " + t->tag + "_interfaces[] = {" + entries + "{nullptr,nullptr}};\n";
}

static String proc_alias(Type* t) {
    bool bound = t->of_object || t->nested;
    String args = bound ? "void*" : "";
    for (const Param& p : t->params) {
        if (!args.empty()) args += ",";
        args += param_type(p);
    }
    String expr = t->result->cpp + "(*)(" + args + ")";
    if (bound) expr = "PsMethod<" + expr + ">";
    if (t->reference) expr = "PsReference<" + t->result->cpp + (args.empty() ? "" : ",") + args + ">";
    return "using " + t->tag + " = " + expr + ";\n";
}

// Each variant part becomes a union of its arms, which can contain others.
static void emit_fields(Type* t, usize& i, int arm, String& out) {
    bool variants = false;
    while (i < t->fields.size()) {
        auto* f = t->fields[i];
        if (f->variant != arm) {
            int inner = outer_arm(t, f->variant, arm);
            if (inner < 0) break;
            if (!variants) out += "union {\n";
            variants = true;
            out += "struct {\n";
            emit_fields(t, i, inner, out);
            out += "};\n";
            continue;
        }
        ++i;
        // A five-byte set (or an array of such sets) still starts at a
        // word boundary. Raising the alignment of its type would change
        // the array stride, so apply it only to the enclosing field.
        Type* elem = f->type;
        while (elem->kind == Kind::Array) elem = elem->base;
        if (elem->kind == Kind::Set && elem->bytes >= 5 && elem->bytes % 8)
            out += "alignas(8) ";
        out += f->type->cpp + " " + f->cpp + ";\n";
    }
    if (variants) out += "};\n";
}

static String emit_struct(Type* t) {
    int cap = t->packed ? 1 : t->alignment;
    String out;
    if (cap > 0 && cap < 8) out += "#pragma pack(push," + std::to_string(cap) + ")\n";
    out += "struct " + t->tag;
    if (t->base) out += " : " + t->base->tag;
    out += " {\n";
    usize next = 0;
    emit_fields(t, next, -1, out);
    // Clear only the managed slots. Pascal leaves the ordinary fields of
    // an out parameter untouched, including padding and variant storage.
    String clear;
    FinalizationOrder order;
    for (auto* f : t->fields) {
        if (f->type->managed) clear += f->cpp + ".ps_clear();";
        order.add(f->type);
    }
    if (!clear.empty()) {
        if (t->kind == Kind::Record) out += "void ps_clear(){" + clear + (t->base && t->base->managed ? t->base->tag + "::ps_clear();" : "") + "}\n";
        // A class releases the fields of the most derived class first.
        // C++ already handles that part, but reverses the order within it.
        if (order.required()) out += "~" + t->tag + "(){" + (t->kind == Kind::Record ? "ps_clear();" : clear) + "}\n";
    }
    if (t->kind == Kind::Class || t->object_type) {
        // C++ may store the first derived field in a base object's tail padding.
        // In Pascal an ancestor reserves its entire rounded instance size.
        Layout l = fields(t, 0, false);
        if (i64 pad = l.rounded() - l.size) out += "unsigned char ps_pad[" + std::to_string(pad) + "];\n";
    }
    out += "};\n";
    if (cap > 0 && cap < 8) out += "#pragma pack(pop)\n";
    return out;
}

} // namespace objects

i64 type_bytes(Type* t) { return objects::layout(t, 0, false).size; }
i64 delphi_stride(Type* t) { return objects::layout(t, 0, true).size; }

void Compiler::prepare_types() {
    prepare_generics();
    // A routine body can introduce more specializations. Existing layouts
    // are closed by then, so only new types need lifetime propagation.
    for (usize i = prepared_types; i < types.size(); ++i) {
        Type* t = types[i].get();
        if ((t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members)
            error(*t->at, "unresolved forward declaration of '" + t->name + "'");
        if (t->kind == Kind::Class || t->object_type) objects::prepare_class(t);
        if (t->kind == Kind::Interface) {
            if (t->base && t->base->kind != Kind::Interface) error(*t->at, "expected a parent interface");
            int slot = 0;
            for (auto* m : t->methods) m->slot = slot++;
        }
        if (t->kind == Kind::Record || t->kind == Kind::Array || t->kind == Kind::Proc) t->bytes = type_bytes(t);
        t->releases_interfaces = t->kind == Kind::Interface && !t->raw_interface;
        t->managed = t->releases_interfaces || t->reference || t->kind == Kind::String || t->kind == Kind::Dynamic;
    }
    // Inline fields and array elements propagate lifetime requirements,
    // including across cycles such as a record with a dynamic array of Self.
    // Class instances and pointers are borrowed handles, never owned fields.
    bool changed = true;
    while (changed) {
        changed = false;
        for (usize i = prepared_types; i < types.size(); ++i) {
            Type* t = types[i].get();
                if (t->releases_interfaces) continue;
            auto inherit = [&](Type* slot) {
                if (slot->managed && !t->managed) t->managed = changed = true;
                if (slot->releases_interfaces) t->releases_interfaces = changed = true;
            };
            if (t->array()) inherit(t->base);
            if (t->kind == Kind::Record) {
                if (t->base) inherit(t->base);
                for (auto* f : t->fields) inherit(f->type);
            }
        }
    }
    for (usize i = prepared_types; i < types.size(); ++i) {
        Type* t = types[i].get();
        if (t->kind == Kind::Record || t->kind == Kind::Class)
            for (auto* f : t->fields)
                if (f->variant >= 0 && f->type->managed)
                    error(*f->at, "a variant arm cannot contain managed fields");
    }
    prepared_types = types.size();
}

void Compiler::number_classes() {
    // Number only after the last specialization. Preorder makes descendants
    // one contiguous interval, independent of the depth of the object's class.
    UnorderedMap<Type*, Vec<Type*>> subclasses;
    for (auto& t : types)
        if (t->kind == Kind::Class) subclasses[t->base].push_back(t.get());
    u32 next = 0;
    auto visit = [&](auto& self, Type* t) -> void {
        t->class_id = next++;
        if (auto it = subclasses.find(t); it != subclasses.end())
            for (auto* child : it->second) self(self, child);
        t->class_count = next - t->class_id;
    };
    for (auto* root : subclasses[nullptr]) visit(visit, root);
}

// Classes past the known ones get their tables from the group itself.
String Compiler::emit_types(const UnorderedSet<Type*>* selected, usize known) {
    String out;
    bool objc = false;
    UnorderedSet<String> interfaces;
    for (usize i = 0; i < types.size(); ++i) {
        auto* t = types[i].get();
        if (selected && !selected->contains(t)) continue;
        if (t->kind == Kind::Record || t->kind == Kind::Class) out += "struct " + t->tag + ";\n";
        if (t->kind == Kind::Interface && interfaces.insert(t->interface_id()).second)
            out += "inline const char " + t->interface_id() + "[] = " + quoted(t->guid.empty() ? t->tag : t->guid) + ";\n";
        if ((t->kind == Kind::Class || t->has_vmt) && i < known) out += "extern " + objects::class_table(t) + ";\n";
        if (!t->objc_name.empty()) objc = true;
    }
    if (objc) out += "extern \"C\" void* objc_getClass(const char*);\n"
                     "extern \"C\" void* sel_registerName(const char*);\n"
                     "extern \"C\" void objc_msgSend(void*,void*);\n";
    // All records and class tags are known here. A field by value requires a
    // complete type. References and pointer parameters may name a later class.
    // Binding a body again repeats the types that were declared inside it.
    UnorderedSet<Type*> emitted;
    UnorderedSet<StringView> repeated;
    auto emit = [&](auto&& self, Type* t) -> void {
        if (!t || !emitted.insert(t).second || (t->late && !repeated.insert(t->tag).second) || t == b.object || t->tag == "PsInterfacedObject") return;
        if (t->kind == Kind::Proc) {
            if (t->result->kind == Kind::Proc) self(self, t->result);
            for (auto& p : t->params) if (p.type->kind == Kind::Proc) self(self, p.type);
            out += objects::proc_alias(t);
        } else if (t->kind == Kind::Class || t->kind == Kind::Record) {
            self(self, t->base);
            for (auto* f : t->fields) {
                Type* base = f->type;
                while (base->array() || (base->kind == Kind::Pointer && base->base)) base = base->base;
                if (base->kind == Kind::Proc || base->kind == Kind::Record) self(self, base);
            }
            out += objects::emit_struct(t);
        }
    };
    for (auto& t : types)
        if (!selected || selected->contains(t.get())) emit(emit, t.get());
    return out;
}

String Compiler::class_test(Type* t) {
    String out = "inline bool " + t->tag + "_is(PsObject* x){return ";
    if (!t->class_count) out += "ps_is(x,&" + t->tag + "_vmt)";
    else if (t->class_count == 1 && !dynamic_classes) out += "ps_exact_class(x,&" + t->tag + "_vmt)";
    else out += "ps_is(x," + std::to_string(t->class_id) + "," + std::to_string(t->class_count) + ")";
    return out + ";}\n";
}

// Tables of the known classes belong to group zero. Each group that needs
// a late specialization defines the same inline copy, which the linker joins.
String Compiler::emit_vtables(usize begin, usize end) {
    String out;
    const bool late = begin != 0;
    const char* linkage = late ? "inline " : "";
    for (usize i = begin; i < end; ++i) {
        auto* t = types[i].get();
        if (t->kind != Kind::Class && !t->has_vmt) continue;
        String tag = t->tag;
        out += objects::interface_tables(*this, t, linkage);
        out += linkage;
        out += objects::class_table(t) + " = {{";
        out += t->base && (t->base->has_vmt || !t->object_type) ? t->base->class_table() + "," : "nullptr,";
        // The owner of an old-style object manages its storage.
        out += quoted(t->at->spelling()) + ",sizeof(" + tag + ")," +
               (t->object_type ? "nullptr,nullptr" : "ps_initialize<" + tag + ">,ps_finalize<" + tag + ">")
            + "," + (t->interfaces.empty() ? "nullptr" : tag + "_interfaces")
            + "," + (late ? "PS_UNNUMBERED" : std::to_string(t->class_id)) + "," + std::to_string(t->class_count) + "},{";
        for (Routine* method : t->slots)
            out += method->abstract ? "(PsCode)&ps_abstract_error," : "(PsCode)&" + method->cpp + ",";
        out += "}};\n";
    }
    if (late) return out;

    auto runtime_error = [&](String name, String kind, String msg, int status) {
        String signature = status == 0 ? "int status,const PsStr& message" : msg.empty() ? "const PsStr& message" : "";
        String text = msg.empty() ? "message" : "PsStr(" + quoted(msg) + ")";
        out += "[[noreturn]] void " + name + "(" + signature + ") {\n";
        auto it = units.find("sysutils");
        auto* sym = it != units.end() ? it->second->exports->local(kind) : nullptr;
        auto* field = sym ? sym->type->member("message") : nullptr;
        if (field && field->role == Role::Field && field->type == b.str) {
            Type* t = sym->type;
            out += "auto* ex = ps_initialize<" + t->tag + ">(" + t->class_table() + ");\n"
                "((" + t->cpp + ")ex)->" + field->cpp + " = " + text + ";\n";
            if (!status)
                if (auto* code = t->member("errorcode"); code && code->role == Role::Field)
                    out += "((" + t->cpp + ")ex)->" + code->cpp + " = status;\n";
            out += "throw PsException(ex);\n";
        } else {
            out += "fprintf(stderr,\"%s\\n\"," + text + ".data()); exit("
                + (status ? std::to_string(status) : "status") + ");\n";
        }
        out += "}\n";
    };
    runtime_error("ps_invalid_cast", "einvalidcast", "Invalid type cast", 219);
    runtime_error("ps_abstract_error", "eabstracterror", "Abstract method called", 211);
    runtime_error("ps_int_overflow", "eintoverflow", "Arithmetic overflow", 215);
    runtime_error("ps_div_zero", "edivbyzero", "Division by zero", 200);
    runtime_error("ps_range_error", "erangeerror", "Range check error", 201);
    runtime_error("ps_assertion_failed", "eassertionfailed", "", 227);
    runtime_error("ps_io_failed", "einouterror", "", 0);
    return out;
}

String Parser::emit_call(Routine* r, Expr callee, const Vec<String>& args) {
    String list;
    for (const String& a : args) list += "," + a;
    bool meta = callee.owner && callee.owner->kind == Kind::ClassRef;
    String self = callee.receiver;
    if (self.empty()) self = "ps_self";
    if (r->owner->kind == Kind::Interface && !r->external) {
        String sig = r->result->cpp + "(*)(PsObject*";
        for (auto& p : r->params) sig += "," + param_type(p);
        return "ps_interface_call<" + sig + ")>(" + self + "," + r->owner->interface_id() + ","
            + std::to_string(r->slot) + list + ")";
    }
    if (!r->owner->objc_name.empty()) {
        if (!r->class_method || !args.empty() || r->result != b.nothing)
            error(*r->at, "only parameterless Objective Pascal class procedures are supported");
        return "objc_msgSend(objc_getClass(" + quoted(r->owner->objc_name) + "),sel_registerName("
            + quoted(r->external_name) + "))";
    }
    if (r->is_static) return r->cpp + "(" + (list.empty() ? list : list.substr(1)) + ")";
    if (r->constructor && callee.type_receiver && callee.owner->kind == Kind::Record) {
        // An advanced record's constructor names the value it initializes.
        String cell = fresh("record");
        return sequenced(callee.owner->cpp + " " + cell + "{};" + r->cpp + "(&" + cell + list + ");", cell);
    }
    if (r->constructor && r->owner->object_type && !callee.inherited && self != "(*ps_self)")
        return "ps_object_init(" + self + "," + callee.owner->class_table() + ",&" + r->cpp + list + ")";
    if (r->constructor && meta && !callee.inherited) {
        // Classes are plain pointers here, so that constructors with similar
        // parameters share one copy of the helper.
        String types;
        for (const Param& p : r->params) {
            bool object = p.type->kind == Kind::Class && p.pass != Pass::Var && p.pass != Pass::Out && p.pass != Pass::ConstRef;
            types += (types.empty() ? "" : ",") + (object ? "PsObject*" : param_type(p));
        }
        return "((" + callee.owner->base->cpp + ")ps_construct<" + types + ">(" + self + ",(void(*)(PsObject*" +
            (types.empty() ? "" : "," + types) + "))&" + r->cpp + "," + std::to_string(r->slot) + list + "))";
    }
    if (r->constructor && !callee.inherited && !r->owner->object_type && callee.owner->kind == Kind::Record &&
        self != "ps_self" && self != "(*ps_self)") {
        String cell = fresh("record");
        return sequenced("auto& " + cell + "=(" + self + ");" + r->cpp + "(&" + cell + list + ");", cell);
    }
    if (r->class_method && !meta) self = callee.owner->object_type ? "(" + self + ").vmt" : "ps_class(" + self + ")";
    if (r->class_method) return r->slot >= 0 && !callee.inherited
        ? "ps_virtual<decltype(&" + r->cpp + ")>(" + self + "," + std::to_string(r->slot) + list + ")"
        : r->cpp + "(" + self + list + ")";
    if (r->owner->record_receiver() && self != "ps_self") self = "ps_record_self(" + self + ")";
    if (r->destructor && !callee.inherited && !r->owner->object_type) return "ps_free(" + self + ")";
    if (r->slot >= 0 && !callee.inherited && r->owner->kind != Kind::Interface)
        return "ps_virtual<decltype(&" + r->cpp + ")>(" + self + "," + std::to_string(r->slot) + list + ")";
    return r->cpp + "(" + self + list + ")";
}

} // namespace Ftl::Pascal
