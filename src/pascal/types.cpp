// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

// Library types refer to these before System declares their members.
void Compiler::setup_objects() {
    Type* obj = b.object = type(Kind::Class, synthetic("TObject"));
    obj->name = "tobject";
    obj->tag = "PsObject";
    obj->cpp = "PsObject*";
    obj->bytes = 8;
    b.metaclass = meta(obj);
    define(&system, obj->at, Role::Type, obj);
    define(&system, synthetic("TClass"), Role::Type, b.metaclass);
}

Code Type::class_table() const {
    if (!objc_name.empty()) return cpp::cast("PsVmt*", cpp::call("objc_getClass", {quoted(objc_name)}));
    return cpp::cast("PsVmt*", cpp::text(vmt(), Level::Unary), true);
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

// Virtual method slots immediately follow the class table header.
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

// Find the direct child of enclosing on the path to arm.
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
        // Delphi 2007 computes index strides before target-specific set padding.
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
            // Pointer targets may declare a larger array than the allocated block.
            if (n == 0 || n > u64(INT64_MAX / max<i64>(item.size, 1))) {
                if (t->at) error(*t->at, "array type is too large");
                fatal("array type is too large");
            }
            if (t->element_bits) return {i64((__int128(n) * t->element_bits + 7) / 8), t->alignment};
            return {item.size * i64(n), item.align};
        }
        case Kind::Record: {
            Layout record = fields(t, depth + 1, delphi);
            return {record.rounded(), record.align};
        }
        default: return {t->bytes, max(1, int(min<i64>(t->bytes, 8)))};
    }
}

bool same_signature(Routine* r, Routine* parent, bool covariant) {
    if (r->class_method != parent->class_method || r->constructor != parent->constructor ||
        r->destructor != parent->destructor || !matching(r->params, parent->params)) return false;
    return same_storage(r->result, parent->result) ||
           (covariant && r->result->kind == Kind::Class && parent->result->kind == Kind::Class &&
            inherits(r->result, parent->result));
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
                if (method->name != parent->name || !same_signature(method, parent, method->is_override) || !t->members->accessible(parent->sym, t)) continue;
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

// Emit nested variant parts as nested unions.
static void emit_fields(Type* t, usize& i, int arm, String& out) {
    bool variants = false;
    while (i < t->fields.size()) {
        auto* f = t->fields[i];
        if (f->variant != arm) {
            int inner = outer_arm(t, f->variant, arm);
            if (inner < 0) break;
            if (!variants) out += "union {\n";
            variants = true;
            // A single field can be a direct union member. GCC rejects
            // types with constructors inside an anonymous struct, even
            // when the default constructor is trivial (e.g. Currency).
            if (inner != f->variant || (i + 1 < t->fields.size() && outer_arm(t, t->fields[i + 1]->variant, arm) == inner)) {
                out += "struct {\n";
                emit_fields(t, i, inner, out);
                out += "};\n";
                continue;
            }
        }
        ++i;
        // Align the field, preserving the byte stride of packed elements and sets.
        Type* elem = f->type;
        while (elem->kind == Kind::Array && !elem->element_bits) elem = elem->base;
        if (elem->element_bits && elem->alignment > 1)
            out += "alignas(" + std::to_string(elem->alignment) + ") ";
        if (elem->kind == Kind::Set && elem->bytes >= 5 && elem->bytes % 8)
            out += "alignas(8) ";
        out += f->type->cpp + " " + f->cpp + ";\n";
    }
    if (variants) out += "};\n";
}

static Routine* lifetime(const Type* t, StringView operation) {
    Symbol* s = t->kind == Kind::Record && t->members ? t->members->local("$operator" + String(operation)) : nullptr;
    return s ? s->routine : nullptr;
}
bool own_lifetime(const Type* t) {
    for (auto* name : {"initialize", "finalize", "addref", "copy"}) if (lifetime(t, name)) return true;
    return false;
}

// Map record lifetime operators to C++ special members. Use ps_start
// and ps_finish for explicit initialization and finalization in existing storage.
static String emit_lifetime(Type* t) {
    const String &tag = t->tag, data = tag + "_data";
    auto call = [&](StringView name, const String& args) {
        auto* r = lifetime(t, name);
        return r ? r->cpp + "(" + args + ");" : String();
    };
    String start = call("initialize", "*this"), finish = call("finalize", "*this"), copy = call("copy", "from,*this");
    String fresh = start.empty() ? "(" + data + "&)from=" + data + "{};" : call("initialize", "from");
    return "struct " + tag + " : " + data + " {\n" +
           tag + "() : " + data + "{} {" + start + "}\n" +
           tag + "(const " + tag + "& from) : " + data + "(from) {" + call("addref", "*this") + "}\n" +
           tag + "(" + tag + "&& from) : " + data + "((" + data + "&&)from) {" + fresh + "}\n" +
           tag + "& operator=(const " + tag + "& from) {" + (copy.empty() ? data + "::operator=(from);" : copy) + "return *this;}\n" +
           tag + "& operator=(" + tag + "&& from) {if(this!=&from){" + finish + data + "::operator=((" + data + "&&)from);" + fresh + "}return *this;}\n" +
           "~" + tag + "() noexcept(false) {" + finish + "}\n" +
           "void ps_start() {" + data + "::ps_start();" + start + "}\n" +
           "void ps_finish() {" + finish + data + "::ps_finish();}\n" +
           "void ps_clear() {ps_finish();ps_start();}\n};\n";
}

static String emit_struct(Type* t) {
    const bool custom = t->custom_lifetime, operators = custom && own_lifetime(t);
    int cap = t->packed ? 1 : t->alignment;
    String out;
    if (cap > 0 && cap < 8) out += "#pragma pack(push," + std::to_string(cap) + ")\n";
    out += "struct " + t->tag + (operators ? "_data" : "");
    if (t->base) out += " : " + t->base->tag;
    out += " {\n";
    usize next = 0;
    emit_fields(t, next, -1, out);
    // Clear only the managed slots. Pascal leaves the ordinary fields of
    // an out parameter untouched, including padding and variant storage.
    String clear, start, finish;
    FinalizationOrder order;
    // An old-style object includes the ancestor's fields before its own.
    // Explicit cleanup of an embedded object skips C++ base destructors.
    if (t->object_type && t->base && t->base->managed) {
        start = t->base->tag + "::ps_start();";
        finish = t->base->tag + (t->base->custom_lifetime ? "::ps_finish();" : "::ps_clear();");
        if (!t->base->custom_lifetime) {
            clear = finish;
            order.add(t->base);
        }
    }
    for (auto* f : t->fields) {
        if (!f->type->managed) continue;
        bool lives = f->type->custom_lifetime;
        finish += f->cpp + (lives ? ".ps_finish();" : ".ps_clear();");
        if (t->kind == Kind::Class) continue;
        start += lives ? f->cpp + ".ps_start();" : "::new((void*)&" + f->cpp + ")" + f->type->cpp + "();";
        // The C++ destructor already finalizes fields with custom lifetime operators.
        if (lives) continue;
        clear += f->cpp + ".ps_clear();";
        order.add(f->type);
    }
    if (t->kind == Kind::Class) {
        // A pool may inspect ordinary fields after CleanupInstance. Finalize
        // managed fields from derived to base without ending the object's lifetime.
        if (!finish.empty()) out += "void ps_cleanup(){" + finish + t->base->tag + "::ps_cleanup();}\n";
    } else if (custom) {
        out += "void ps_start(){" + start + "}\nvoid ps_finish(){" + finish + "}\nvoid ps_clear(){ps_finish();ps_start();}\n";
        if (order.required()) out += "~" + t->tag + (operators ? "_data" : "") + "(){" + clear + "}\n";
    } else if (!clear.empty()) {
        if (t->object_type) out += "void ps_start(){" + start + "}\n";
        out += "void ps_clear(){" + clear + "}\n";
        if (order.required()) out += "~" + t->tag + "(){ps_clear();}\n";
    }
    if (t->kind == Kind::Class || t->object_type) {
        // C++ may store the first derived field in a base object's tail padding.
        // In Pascal an ancestor reserves its entire rounded instance size.
        Layout l = fields(t, 0, false);
        if (i64 pad = l.rounded() - l.size) out += "unsigned char ps_pad[" + std::to_string(pad) + "];\n";
    }
    out += "};\n";
    if (operators) out += emit_lifetime(t);
    if (cap > 0 && cap < 8) out += "#pragma pack(pop)\n";
    return out;
}

} // namespace objects

i64 type_bytes(Type* t) { return objects::layout(t, 0, false).size; }
i64 delphi_stride(Type* t) { return objects::layout(t, 0, true).size; }

bool Type::contains_file() const {
    UnorderedSet<const Type*> visited;
    auto check = [&](auto& self, const Type* t) -> bool {
        if (t->kind == Kind::Array) return self(self, t->base);
        if (t->kind == Kind::Record && visited.insert(t).second) {
            if (t->base && self(self, t->base)) return true;
            for (auto* f : t->fields)
                if (self(self, f->type)) return true;
        }
        return t->file();
    };
    return check(check, this);
}

void Compiler::prepare_types() {
    prepare_generics();
    // Only late specializations need another lifetime pass. Existing layouts are final.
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
        t->releases_interfaces = t->kind == Kind::Variant || (t->kind == Kind::Interface && !t->raw_interface);
        t->custom_lifetime = objects::own_lifetime(t);
        t->managed = t->custom_lifetime || t->releases_interfaces || t->reference || t->kind == Kind::String || t->kind == Kind::Dynamic;
        // Packed writes merge bits and ShortString resize reads the old length.
        t->needs_init = t->managed || t->file() || t->element_bits || t->kind == Kind::ShortString;
    }
    // Inline fields and array elements propagate lifetime requirements,
    // including across cycles such as a record with a dynamic array of Self.
    // Class instances and pointers are borrowed handles, never owned fields.
    bool changed = true;
    while (changed) {
        changed = false;
        for (usize i = prepared_types; i < types.size(); ++i) {
            Type* t = types[i].get();
            if (t->releases_interfaces && t->custom_lifetime) continue;
            auto inherit = [&](Type* slot) {
                if (slot->custom_lifetime && !t->custom_lifetime && (t->kind == Kind::Record || t->kind == Kind::Array))
                    t->custom_lifetime = changed = true;
                if (slot->managed && !t->managed) t->managed = changed = true;
                if (slot->needs_init && !t->needs_init) t->needs_init = changed = true;
                if (slot->releases_interfaces && !t->releases_interfaces) t->releases_interfaces = changed = true;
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
        if (t->kind == Kind::BinaryFile && t->base && (t->base->managed || t->base->contains_file()))
            error(*t->at, "a typed file cannot contain managed values or files");
        if (t->kind == Kind::Record || t->kind == Kind::Class)
            for (auto* f : t->fields)
                if (f->variant >= 0 && f->type->managed)
                    error(*f->at, "a variant arm cannot contain managed fields");
    }
    prepared_types = types.size();
}

void Compiler::number_classes() {
    // Preorder numbering assigns each class and its descendants a contiguous ID range.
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

// Each group emits inline vtables for its late specializations.
String Compiler::emit_types(const UnorderedSet<Type*>* selected, usize known, WrittenTypes& written) {
    String out;
    bool objc = false;
    for (usize i = written.next; i < types.size(); ++i) {
        auto* t = types[i].get();
        if (selected && !selected->contains(t)) continue;
        if (t->kind == Kind::Record || t->kind == Kind::Class) out += "struct " + t->tag + ";\n";
        if (t->kind == Kind::Interface && written.interfaces.insert(t->interface_id()).second)
            out += "inline const PsInterfaceId " + t->interface_id() + "[1] = {{{" + guid_bytes(t->raw_interface ? String() : t->guid) + "}," +
                   quoted(t->guid.empty() ? t->tag : t->guid) + "}};\n";
        if (!t->objc_name.empty()) objc = true;
        else if (t->kind == Kind::Class || t->has_vmt) out += (i < known ? "extern " : "extern inline ") + objects::class_table(t) + ";\n";
    }
    if (objc) out += "extern \"C\" void* objc_getClass(const char*);\n"
                     "extern \"C\" void* object_getClass(void*);\n"
                     "extern \"C\" void* sel_registerName(const char*);\n"
                     "extern \"C\" void objc_msgSend(void*,void*);\n";
    // Emit by-value dependencies first. Forward declarations suffice for pointers
    // and references. Rebinding a body can repeat its local types.
    auto emit = [&](auto&& self, Type* t) -> void {
        if (!t || !written.done.insert(t).second || (t->late && !written.late.insert(t->tag).second) || t == b.object) return;
        if (t->kind == Kind::Proc) {
            if (t->result->kind == Kind::Proc) self(self, t->result);
            for (auto& p : t->params) if (p.type->kind == Kind::Proc) self(self, p.type);
            out += objects::proc_alias(t);
        } else if (t->kind == Kind::Class || t->kind == Kind::Record) {
            self(self, t->base);
            for (auto* f : t->fields) {
                Type* base = f->type;
                bool embedded = true;
                while (base->array() || (base->kind == Kind::Pointer && base->base)) {
                    // Only fixed arrays embed their elements. A procedure
                    // alias still needs a definition behind a pointer.
                    embedded &= base->kind == Kind::Array;
                    base = base->base;
                }
                if (base->kind == Kind::Proc || (embedded && base->kind == Kind::Record)) self(self, base);
            }
            if (t->custom_lifetime && t->kind == Kind::Record)
                for (auto* name : {"initialize", "finalize", "addref", "copy"})
                    if (auto* r = objects::lifetime(t, name)) out += prototype(r);
            out += objects::emit_struct(t);
        }
    };
    for (; written.next < types.size(); ++written.next) {
        Type* t = types[written.next].get();
        if (!selected || selected->contains(t)) emit(emit, t);
    }
    return out;
}

String Compiler::class_test(Type* t) {
    String out = "inline bool " + t->tag + "_is(PsObject* x){return ";
    if (!t->class_count) out += "ps_is(x,&" + t->tag + "_vmt)";
    else if (t->class_count == 1 && !dynamic_classes) out += "ps_exact_class(x,&" + t->tag + "_vmt)";
    else out += "ps_is(x," + std::to_string(t->class_id) + "," + std::to_string(t->class_count) + ")";
    return out + ";}\n";
}

// Group zero owns the initial vtables. The linker merges duplicate inline
// vtables for late specializations.
String Compiler::emit_vtables(usize begin, usize end) {
    String out;
    const bool late = begin != 0;
    const char* linkage = late ? "inline " : "";
    for (usize i = begin; i < end; ++i) {
        auto* t = types[i].get();
        if ((t->kind != Kind::Class && !t->has_vmt) || !t->objc_name.empty()) continue;
        String tag = t->tag;
        out += objects::interface_tables(*this, t, linkage);
        String counting = objects::counting_table(t, b.iinterface);
        if (!counting.empty()) out += linkage + ("PsInterfaceSlot " + tag) + "_counting[] = {" + counting + "};\n";
        String info = class_info(t, linkage);
        out += info;
        out += linkage;
        out += objects::class_table(t) + " = {{";
        out += t->base && (t->base->has_vmt || !t->object_type) ? t->base->vmt() + "," : "nullptr,";
        // The owner of an old-style object manages its storage.
        out += quoted(t->at->spelling()) + "\"\\0\"" + quoted(rtti::unit_title(t)) + ",sizeof(" + tag + ")," +
               (t->object_type ? "nullptr,nullptr" : "ps_initialize<" + tag + ">,ps_finalize<" + tag + ">")
            + "," + (t->interfaces.empty() ? "nullptr" : tag + "_interfaces") + "," + (counting.empty() ? "nullptr" : tag + "_counting")
            + "," + (info.empty() ? String("nullptr") : "&" + tag + "_info.info")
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
            out += "auto* ex = ps_new_instance(" + t->vmt() + ");\n"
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

// Share the call signature for classes passed by value. References still
// need the exact pointer type, and allocation always returns PsObject*.
static String call_types(const Routine* r, bool allocate = false) {
    String types;
    if (!allocate) types = r->result->kind == Kind::Class ? "PsObject*" : r->result->cpp;
    for (const Param& p : r->params) {
        if (!types.empty()) types += ",";
        bool value = p.pass == Pass::Value || p.pass == Pass::Const;
        types += value && p.type->kind == Kind::Class ? "PsObject*" : param_type(p);
    }
    return types;
}

Code Parser::emit_call(Routine* r, Expr callee, const Vec<Code>& args) {
    bool meta = callee.owner && callee.owner->kind == Kind::ClassRef;
    Code self = callee.rest->receiver ? callee.rest->receiver : cpp::name("ps_self");
    auto list = [&](InitList<cpp::Piece> first) {
        Vec<Code> all;
        for (const auto& x : first) all.push_back(x.code);
        all.insert(all.end(), args.begin(), args.end());
        return all;
    };
    auto direct = [&](Code object) { return cpp::call(cpp::name(r), object ? list({object}) : args); };
    // Indirect calls return class instances as PsObject*.
    auto returned = [&](Code call) { return r->result->kind == Kind::Class ? cpp::cast(r->result, call) : call; };
    auto virtual_call = [&](bool instance) {
        String slot = std::to_string(r->slot);
        if (instance && r->owner->object_type) {
            // The table pointer of an old-style object has no fixed offset.
            String sig = r->result->cpp + "(*)(" + r->owner->tag + "*";
            for (auto& p : r->params) sig += "," + param_type(p);
            return cpp::call("ps_object_virtual<" + sig + ")>", list({self, slot}));
        }
        return returned(cpp::call((instance ? "ps_virtual<" : "ps_class_virtual<") + call_types(r) + ">", list({self, slot})));
    };
    if (r->owner->kind == Kind::Interface && !r->external)
        return returned(cpp::call("ps_interface_call<" + call_types(r) + ">", list({self, r->owner->interface_id(), std::to_string(r->slot)})));
    if (!r->owner->objc_name.empty()) {
        // The target ABI assigns registers from the method's exact signature.
        if (r->class_method && !meta) self = cpp::call("object_getClass", {self});
        String signature = r->result->cpp + "(*)(void*,void*";
        for (const Param& param : r->params) signature += "," + param_type(param);
        Code send = cpp::cast(signature + ")", cpp::name("objc_msgSend"));
        return cpp::call(send, list({self, cpp::call("sel_registerName", {quoted(r->external_name)})}));
    }
    if (r->is_static) return direct(nullptr);
    bool own = cpp::is(self, "ps_self"), own_record = cpp::own_record(self);
    if (r->constructor && callee.type_receiver && callee.owner->kind == Kind::Record) {
        // An advanced record's constructor names the value it initializes.
        Code cell = fresh("record");
        return cpp::sequence({cpp::splice(Level::Loose, {callee.owner->cpp + " ", cell, "{};"}), cpp::run(direct(cpp::address(cell)))}, cell, !proc);
    }
    if (r->constructor && r->owner->object_type && !callee.inherited && !own_record)
        return cpp::call("ps_object_init", list({self, callee.owner->vmt(), cpp::address(cpp::name(r))}));
    if (r->constructor && meta && !callee.inherited) {
        // Virtual constructors use the class slot. An abstract one has no entry point.
        Code fn = r->slot >= 0 ? cpp::name("nullptr") : cpp::cast("PsCode", cpp::address(cpp::name(r)));
        return cpp::cast(callee.owner->base, cpp::call("ps_construct<" + call_types(r, true) + ">",
            list({cpp::assigned(self), fn, std::to_string(r->slot)})));
    }
    if (r->constructor && !callee.inherited && !r->owner->object_type && callee.owner->kind == Kind::Record && !own && !own_record) {
        Code cell = fresh("record");
        return cpp::sequence({cpp::bind(Node::Reference, cell, self), cpp::run(direct(cpp::address(cell)))}, cell, !proc);
    }
    if (r->class_method && !meta) self = callee.owner->object_type ? cpp::field(self, false, "vmt") : cpp::compute("ps_class", {self});
    if (r->class_method) return r->slot >= 0 && !callee.inherited ? virtual_call(false) : direct(self);
    if (r->owner->record_receiver() && !own) {
        self = cpp::receiver(self);
    }
    if (r->destructor && !callee.inherited && !r->owner->object_type) return cpp::call("ps_free", {self});
    if (r->slot >= 0 && !callee.inherited && r->owner->kind != Kind::Interface)
        return virtual_call(true);
    return direct(self);
}

} // namespace Ftl::Pascal
