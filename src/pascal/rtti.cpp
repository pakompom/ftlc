// MIT License, see LICENSE
#include "pascal/declarations.h"

// RTTI references use the address of a type info pointer (PPTypeInfo).
// Each type has one shared PsType::self slot across objects. Classes use
// the VMT's info slot and include published properties when TypInfo is linked.
namespace Ftl::Pascal {

namespace rtti {

// Ordinals in System.TTypeKind, including the Unix WideString ABI.
int kind(const Type* t) {
    switch (t->kind) {
        case Kind::Void: return 1; // FPC represents $void as a zero-sized tkInteger.
        case Kind::Int: return t->bytes != 8 ? 1 : t->uns ? 20 : 19;
        case Kind::Char: return t->wide ? 17 : 2;
        case Kind::Enum: return 3;
        case Kind::Float: return 4;
        case Kind::Set: return 5;
        case Kind::Proc: return t->of_object ? 6 : 23;
        case Kind::ShortString: return 7;
        case Kind::String: return t->wide ? 24 : 9;
        case Kind::Array: return 12;
        case Kind::Record: return t->object_type ? 16 : 13;
        case Kind::Interface: return t->raw_interface ? 22 : 14;
        case Kind::Class: return 15;
        case Kind::Bool: return 18;
        case Kind::Variant: return 11;
        case Kind::Dynamic: return 21;
        case Kind::ClassRef: return 28;
        case Kind::Pointer: return 29;
        case Kind::Opaque: return 13;
        case Kind::TextFile: case Kind::BinaryFile: return 0; // FPC emits a tkUnknown descriptor for files.
        default: return 0;
    }
}

static String name(const Type* t) {
    if (t->kind == Kind::Void) return "$void";
    if (t->declared) return t->declared->spelling();
    if (t->at) return t->kind == Kind::Class ? t->at->spelling() : String();
    if (t->name == "integer") return "LongInt";
    if (t->name == "cardinal") return "LongWord";
    if (t->name == "string") return "AnsiString";
    if (t->name == "char") return "AnsiChar";
    for (auto name : {"ShortInt","Byte","SmallInt","Word","Int64","QWord","Boolean","ByteBool","WordBool",
                      "LongBool","WideChar","Single","Double","Currency","AnsiString","UTF8String","RawByteString","WideString","ShortString","Pointer","Text",
                      "PChar","PWideChar","PInteger","TClass"})
        if (fold(name) == t->name) return name;
    return t->name;
}

// Enum RTTI requires contiguous ordinals. A positive first ordinal counts as a gap.
bool contiguous(const Type* t) {
    i64 next = min<i64>(0, t->fields[0]->value->value);
    for (auto* v : t->fields)
        if (v->value->value != next++) return false;
    return true;
}

// Values of TOrdType.
static int ordinal(i64 bytes, bool uns) { return (bytes == 1 ? 0 : bytes == 2 ? 2 : bytes == 4 ? 4 : 6) + uns; }

static const Type* enumeration(const Type* t) {
    while (t->base && t->base->kind == t->kind) t = t->base;
    return t;
}

// Encode a ShortString as octal escapes without surrounding quotes.
static String counted(const String& text) {
    String out;
    String s = char(min<usize>(text.size(), 255)) + text.substr(0, 255);
    char buf[8];
    for (u8 c : s) std::snprintf(buf, sizeof buf, "\\%03o", c), out += buf;
    return out;
}
String unit_title(const Type* t) {
    const Module* m = t->members && t->members->module ? t->members->module : t->module;
    return m && m->path != "<system>" ? m->title : String("System");
}
static String unit_name(const Type* t) { return counted(unit_title(t)); }

// TVarType code for a dynamic array element.
static int variant_type(const Type* t) {
    switch (t->kind) {
        case Kind::Int: return t->uns ? (t->bytes == 1 ? 17 : t->bytes == 2 ? 18 : t->bytes == 4 ? 19 : 21)
                                      : (t->bytes == 1 ? 16 : t->bytes == 2 ? 2 : t->bytes == 4 ? 3 : 20);
        case Kind::Float: return t->currency ? 6 : t->bytes == 4 ? 4 : t->name == "tdatetime" ? 7 : 5;
        case Kind::Bool: return 11;
        case Kind::String: return t->wide ? 258 : 256;
        default: return -1;
    }
}

struct Describer {
    Compiler& c;

    String cell(Type* t) { return c.type_cell(t); }

    String parameters(const Type* t) {
        // Two bytes of TParamFlags followed by parameter and type names, padded to even length.
        String out;
        int n = 0;
        auto add = [&](int flags, const String& name, const String& type) {
            ++n;
            char buf[16];
            std::snprintf(buf, sizeof buf, "\\%03o\\%03o", flags & 255, flags >> 8);
            out += buf + counted(name) + counted(type);
            if ((out.size() / 4) % 2) out += "\\000";
        };
        enum { Var = 1, Const = 2, Array = 4, Address = 8, Reference = 16, Out = 32, ConstRef = 64, Hidden = 128, High = 256, Self = 512 };
        if (t->of_object) add(Hidden | Self, "$self", "Pointer");
        for (const Param& p : t->params) {
            int flags = p.pass == Pass::Var ? Var : p.pass == Pass::Const ? Const : p.pass == Pass::Out ? Out :
                        p.pass == Pass::ConstRef ? ConstRef : 0;
            Type* type = p.type;
            bool open = type->kind == Kind::Open;
            if (open) flags |= Array | Reference, type = type->base;
            else if (type->kind == Kind::Class) flags |= Address;
            String name = p.at ? p.at->spelling() : p.name;
            add(flags, name, type->kind == Kind::Untyped ? String() : rtti::name(type));
            if (open) {
                for (char& c : name) if (c >= 'a' && c <= 'z') c -= 32;
                add(Const | Hidden | High, "$high" + name, "Int64");
            }
        }
        if (t->result->kind != Kind::Void) out += counted(rtti::name(t->result));
        else out += "\\000";
        return std::to_string(t->result->kind != Kind::Void) + "," + std::to_string(n) + ",\"" + out + "\"";
    }

    // The C++ type of the data and its initializer.
    Pair<String, String> data(Type* t) {
        auto number = [](i64 v) { return std::to_string(v); };
        auto bounds = [&](int ord, i64 low, i64 high, const String& base = "nullptr") {
            return "{" + number(ord) + "," + number(i32(low)) + "LL," + number(i32(high)) + "LL," + base + "}";
        };
        switch (t->kind) {
            case Kind::Int:
                if (t->bytes == 8) return {"PsWideOrdinal", t->uns ? "{0,-1}" : "{INT64_MIN,INT64_MAX}"};
                // Use unsigned RTTI only if the upper bound exceeds the signed range.
                return {"PsOrdinal", bounds(ordinal(t->bytes, t->high >= i64(1) << (8 * t->bytes - 1)), t->low, t->high)};
            case Kind::Char: return {"PsOrdinal", bounds(ordinal(t->bytes, true), t->low, t->high)};
            case Kind::Bool:
                return {"PsOrdinal", t->wide_bool() ? bounds(ordinal(t->bytes, false), INT32_MIN, INT32_MAX) : bounds(1, 0, 1)};
            case Kind::Enum: {
                const Type* root = enumeration(t);
                String names;
                for (auto* v : t->fields)
                    if (v->value->value >= t->low && v->value->value <= t->high) names += counted(v->at->spelling());
                names += unit_name(t);
                return {"PsEnumeration<" + number(names.size() / 4 + 1) + ">",
                        "{" + bounds(ordinal(t->bytes, t->low >= 0), t->low, t->high, root == t ? "nullptr" : cell(const_cast<Type*>(root))) + ",\"" + names + "\"}"};
            }
            case Kind::Float: return {"PsSmallData", "{" + number(t->currency ? 4 : t->bytes == 4 ? 0 : 1) + "}"};
            case Kind::ShortString: return {"PsSmallData", "{" + number(t->high) + "}"};
            case Kind::String: return {"PsSmallData", "{" + number(t->code_page) + "}"};
            case Kind::Set:
                return {"PsSetData", "{" + number(t->bytes == 1 || t->bytes == 2 || t->bytes == 4 ? ordinal(t->bytes, true) : 1) + "," +
                                     number(t->first_bit) + "," + number(t->bytes) + "," + (t->base ? cell(t->base) : String("nullptr")) + "}"};
            case Kind::Proc:
                if (t->of_object) {
                    String text = parameters(t);
                    return {"PsMethodData<" + number((text.size() - text.find('"') - 2) / 4 + 1) + ">", "{" + text + "}"};
                }
                return {"PsProcData", "{0,0," + (t->result->kind == Kind::Void ? String("nullptr") : cell(t->result)) + "," + number(t->params.size()) + "}"};
            case Kind::Array: {
                i64 count = 1;
                String dims;
                int n = 0;
                Type* item = t;
                do {
                    count *= item->high - item->low + 1;
                    Type* index = item->index;
                    if (!index || (index->kind == Kind::Int && index->at && !index->declared)) {
                        i64 lo = item->low, hi = item->high;
                        index = lo >= INT8_MIN && hi <= INT8_MAX ? c.b.i8 : lo >= 0 && hi <= UINT8_MAX ? c.b.u8 :
                                lo >= INT16_MIN && hi <= INT16_MAX ? c.b.i16 : lo >= 0 && hi <= UINT16_MAX ? c.b.u16 : c.b.i32;
                    }
                    dims += cell(index) + ",";
                    ++n;
                    item = item->base;
                } while (item->kind == Kind::Array);
                return {"PsArrayData<" + number(n) + ">", "{" + number(type_bytes(t)) + "," + number(count) + "," + cell(item) + "," + number(n) + ",{" + dims + "}}"};
            }
            case Kind::Dynamic: {
                String data = "PsDynamicData<" + number(unit_name(t).size() / 4 + 1) + ">";
                return {data, "{{sizeof(" + t->base->cpp + ")," + cell(t->base) + "," + number(variant_type(t->base)) +
                        ",__builtin_offsetof(" + data + ",change)," + (t->base->managed ? cell(t->base) : String("nullptr")) +
                        "},\"" + unit_name(t) + "\",&ps_dynarray_change<" + t->base->cpp + ">}"};
            }
            case Kind::Record: {
                String fields;
                usize n = 0;
                // Flatten anonymous contains records into the enclosing record.
                auto list = [&](auto& self, const Type* record, const String& path) -> void {
                    for (auto* f : record->fields) {
                        if (f->name[0] == '$' && f->type->kind == Kind::Record) self(self, f->type, path + f->field_path() + ".");
                        else if (f->name[0] != '$') ++n, fields += "{" + cell(f->type) + ",__builtin_offsetof(" + t->cpp + "," + path + f->field_path() + ")},";
                    }
                };
                list(list, t, {});
                return {"PsRecordData<" + number(max<usize>(1, n)) + ">", "{sizeof(" + t->cpp + ")," + number(n) + ",{" + (n ? fields : String("{}")) + "}}"};
            }
            case Kind::Interface: {
                String unit = unit_name(t), id = t->raw_interface ? counted(t->guid) : String();
                int flags = t->guid.empty() ? 0 : t->raw_interface ? 8 : 1;
                String guid = guid_text(t->guid).empty() ? String("0") : guid_bytes(t->guid);
                return {"PsInterfaceData<" + number((unit.size() + id.size()) / 4 + 1) + ">",
                        "{" + (t->base ? cell(t->base) : String("nullptr")) + "," + number(flags) + ",{" + guid + "},\"" + unit + id + "\"}"};
            }
            case Kind::ClassRef: return {"PsPointerData", "{" + cell(t->base) + "}"};
            case Kind::Pointer: return {"PsPointerData", "{" + (!t->base || t == c.b.ptr ? String("nullptr") : cell(t->base)) + "}"};
            default: return {"PsSmallData", "{0}"};
        }
    }
};

// Encode a property accessor for TPropInfo.PropProcs.
enum { Field, Static, Virtual, Constant };
struct Access { int kind; String value; };

static Access access(Compiler& c, const Property::Accessor& a) {
    if (a.empty()) return {Constant, "0"};
    if (Routine* r = a.path.back()->routine) {
        if (r->slot >= 0) return {Virtual, std::to_string(r->slot)};
        c.reference(r);
        return {Static, "(intptr_t)&" + r->cpp};
    }
    if (a.path.front()->role == Role::Var) return {Static, "0"};
    String path;
    for (auto* s : a.path) path += (path.empty() ? "" : ".") + s->field_path();
    return {Field, "(intptr_t)__builtin_offsetof(" + a.owner->tag + "," + path + ")"};
}

// Republished properties retain their inherited index.
static Vec<Symbol*> properties(Type* t) {
    Vec<Symbol*> out;
    if (t->base) out = properties(t->base);
    for (auto* s : t->reflected) {
        if (s->role != Role::Property || s->visibility != Visibility::Published || s->property->class_member) continue;
        auto old = std::ranges::find(out, s->name, &Symbol::name);
        if (old != out.end()) *old = s;
        else out.push_back(s);
    }
    return out;
}

// Use normal Pascal property lowering for method calls. The resulting adapter
// knows the signature, including hidden results, index constants and constrefs.
static String adapter(Compiler& c, Symbol* s, bool write, const String& item, const String& linkage, String& out) {
    auto& a = write ? s->property->writer : s->property->reader;
    if (a.empty() || a.path.front()->role == Role::Field) return "nullptr";
    Type* owner = s->scope->owner;
    Code self = cpp::cast(owner->tag + "*", cpp::name("instance"));
    if (owner->kind == Kind::Record) self = cpp::deref(self);
    Code buffer = cpp::deref(cpp::cast(s->type->cpp + "*", cpp::name("buffer")));
    Code expr = c.access_property(owner, self, s, s->type, write ? buffer : nullptr);
    String name = item + (write ? "_set" : "_get");
    if (auto* v = a.path.front(); v->role == Role::Var)
        out += String("extern ") + (v->threadvar ? "thread_local " : "") + v->type->cpp + (v->type->custom_lifetime ? "& " : " ") + v->cpp + ";\n";
    out += linkage + "void " + name + "(void* instance,void* buffer){" + (write ? "" : cpp::text(buffer) + "=") +
           cpp::text(Scheduler(c.temporary, false).lower(expr)) + ";}\n";
    return name;
}

struct MemberTables {
    String props = "nullptr", extra = "nullptr";
    usize own = 0, total = 0;
};

// Published properties retain their TypInfo indices. Extended RTTI has a
// separate selection and shares the property descriptor for common members.
static MemberTables members(Compiler& c, Type* t, const String& tag, const String& linkage, String& out) {
    MemberTables result;
    if (!c.describes_classes()) return result;
    bool extended = c.units.contains("rtti");
    auto all = t->kind == Kind::Class ? properties(t) : Vec<Symbol*>();
    result.total = all.size();
    String list, entries;
    usize count = 0, num = 0;
    for (auto* s : t->reflected) {
        if (s->routine) continue;
        bool shared = s->property && s->property->class_member;
        bool published = s->property && !shared && s->visibility == Visibility::Published;
        bool selected = rtti::selected(t, s);
        if (!published && !(extended && selected)) continue;
        String item = tag + "_p" + std::to_string(num++);
        String name = s->at->spelling(), type = c.type_cell(s->type);
        String place, get_value = "nullptr", set_value = "nullptr";
        if (s->property) {
            const auto& spec = *s->property;
            const auto& streaming = spec.streaming;
            auto get = access(c, spec.reader), set = access(c, spec.writer), stored = access(c, streaming.stored);
            if (streaming.stored.empty()) stored.value = streaming.always ? "1" : "0";
            int procs = get.kind | set.kind << 2 | stored.kind << 4 | (spec.fixed_index ? 64 : 0);
            auto* writer = spec.writer.empty() ? nullptr : spec.writer.path.back()->routine;
            bool by_reference = writer && !writer->params.empty() && writer->params.back().cpp_reference();
            String index = spec.fixed_index ? std::to_string(i32(spec.fixed_index->value)) : "0";
            i32 none = s->type->str() || (s->type->real() && !s->type->currency) ? 0 : INT32_MIN;
            int id = -1;
            if (published) {
                id = int(std::ranges::find(all, s) - all.begin());
                list += "&" + item + ",";
                ++result.own;
            }
            out += linkage + "PsProperty<" + std::to_string(name.size() + 1) + "> " + item + "={" + type + "," + get.value + "," +
                   set.value + "," + stored.value + "," + index + "," + std::to_string(streaming.initial.value_or(none)) + "LL," + std::to_string(id) +
                   "," + std::to_string(procs) + "," + std::to_string(name.size()) + "," + quoted(name) +
                   (by_reference ? ",1};\n" : ",0};\n");
            if (!extended) continue;
            get_value = adapter(c, s, false, item, linkage, out);
            set_value = adapter(c, s, true, item, linkage, out);
            place = "(intptr_t)&" + item;
        } else place = "__builtin_offsetof(" + t->tag + "," + s->field_path() + ")";
        auto attrs = c.attribute_list(s->at, item + "_attrs", linkage, out);
        bool strict = s->visibility == Visibility::StrictPrivate || s->visibility == Visibility::StrictProtected;
        int flags = published | (selected << 1) | (shared << 2) | (strict << 3);
        entries += "{" + (s->property ? String("nullptr") : quoted(name)) + "," + type + "," + place + "," + attrs + "," +
                   get_value + "," + set_value + "," + std::to_string(visibility(s->visibility)) + "," + std::to_string(flags) + "},";
        ++count;
    }
    if (!list.empty()) {
        result.props = tag + "_props";
        out += linkage + "const void* const " + result.props + "[]={" + list + "};\n";
    }
    if (!extended) return result;
    auto attrs = c.attribute_list(t->at, tag + "_attrs", linkage, out);
    if (!count && attrs == "nullptr") return result;
    String data = "nullptr";
    if (count) {
        data = tag + "_members";
        out += linkage + "const PsDataMember " + data + "[]={" + entries + "};\n";
    }
    out += linkage + "const PsExtended " + tag + "_extra={" + attrs + "," + data + "," + std::to_string(count) + "};\n";
    result.extra = "&" + tag + "_extra";
    return result;
}

bool publishable(const Type* t) {
    switch (t->kind) {
        case Kind::Enum: return contiguous(enumeration(t));
        case Kind::Set: return t->bytes <= 8;
        case Kind::Proc: return t->of_object;
        case Kind::Int: case Kind::Bool: case Kind::Char: case Kind::Float: case Kind::ShortString: case Kind::String:
        case Kind::Class: case Kind::ClassRef: case Kind::Interface: case Kind::Dynamic: case Kind::Variant: return true;
        default: return false;
    }
}

} // namespace rtti

String Compiler::type_cell(Type* t) {
    if (t == b.extended) t = b.dbl;
    if (t->kind == Kind::Class) return t->objc_name.empty() ? "&" + t->tag + "_vmt.info" : "nullptr";
    int kind = rtti::kind(t);
    if ((!kind && !t->file()) || (t->kind == Kind::Enum && !rtti::contiguous(rtti::enumeration(t)))) return "nullptr";
    char name[32];
    std::snprintf(name, sizeof name, "ps_type_%016llx", (unsigned long long)Words::hash(type_key(t)));
    // Insert before recursion to handle mutually recursive types.
    if (auto [it, fresh] = type_infos.try_emplace(name); fresh) {
        String metadata, extra = "nullptr";
        if (t->kind == Kind::Record && units.contains("rtti"))
            extra = rtti::members(*this, t, name, "inline ", metadata).extra;
        auto [type, data] = rtti::Describer{*this}.data(t);
        String text = rtti::name(t).substr(0, 255);
        String head = "PsType<" + std::to_string(text.size() + 1) + "," + type + "> " + name;
        auto mode = t->custom_lifetime ? "ps_custom" : t->managed ? "ps_managed" : "ps_unmanaged";
        String storage = t->kind == Kind::Void ? "PS_EMPTY_VALUE" :
            "PS_VALUE_TYPE(" + extra + "," + mode + "," + t->cpp + ")";
        type_infos[name] = {"extern inline " + head + ";\n",
                            metadata + "inline " + head + "={&" + name + ".info," + storage + "{" + std::to_string(kind) + "," + std::to_string(text.size()) + "," +
                            quoted(text) + "," + data + "}};\n"};
    }
    return String("&") + name + ".self";
}

// Return nullopt for types without RTTI.
Optional<Expr> Compiler::type_info(Type* t) {
    if (t->kind == Kind::Class && t->objc_name.empty()) return Expr(b.ptr, cpp::compute("ps_class_info", {t->vmt()}));
    String cell = type_cell(t);
    if (cell == "nullptr") return {};
    Expr e(b.ptr, cpp::cast("void*", cpp::text(cell.substr(0, cell.size() - 5) + ".info", Level::Unary)));
    e.static_value = true;
    return e;
}

String Compiler::declare_type_infos(StringView text, UsedTypeInfos& used) const {
    constexpr usize length = 8 + 16;
    String out;
    if (type_infos.empty()) return out;
    for (usize i = 0; (i = text.find("ps_type_", i)) != StringView::npos; i += length) {
        auto it = type_infos.find(String(text.substr(i, length)));
        if (it != type_infos.end() && used.emplace(it->first, &it->second).second) out += it->second.declaration;
    }
    return out;
}

String Compiler::define_type_infos(UsedTypeInfos& used) const {
    String declarations, definitions;
    UnorderedSet<const TypeInfo*> done;
    for (bool more = true; more;) {
        more = false;
        Vec<const TypeInfo*> pending;
        for (auto& [name, info] : used)
            if (done.insert(info).second) pending.push_back(info);
        for (auto* info : pending) {
            declarations += declare_type_infos(info->definition, used);
            definitions += info->definition;
            more = true;
        }
    }
    return declarations + definitions;
}

bool Compiler::describes_classes() const { return units.contains("typinfo"); }

// Omit class metadata when no published members or TypInfo queries require it.
String Compiler::class_info(Type* t, const String& linkage) {
    using namespace rtti;
    String methods, fields, out;
    usize method_count = 0, field_count = 0;
    for (auto* s : t->reflected) {
        if (s->visibility != Visibility::Published) continue;
        if (s->routine) {
            if (s->routine->constructor || s->routine->destructor || s->routine->class_init) continue;
            if (!s->routine->abstract) reference(s->routine);
            ++method_count;
            methods += "{\"" + counted(s->at->spelling()) + "\",(intptr_t)&" + (s->routine->abstract ? "ps_abstract_error" : s->routine->cpp) + "},";
        } else if (s->role == Role::Field) {
            ++field_count;
            fields += "{\"" + counted(s->at->spelling()) + "\",(intptr_t)__builtin_offsetof(" + t->tag + "," + s->cpp + ")},";
        }
    }
    if (!describes_classes() && methods.empty() && fields.empty()) return {};
    auto data = members(*this, t, t->tag, linkage, out);
    auto table = [&](const char* suffix, const String& items, usize count) -> String {
        if (!count) return "nullptr";
        String n = std::to_string(count);
        out += linkage + "const PsPublishedTable<" + n + "> " + t->tag + suffix + "={{" + n + "},{" + items + "}};\n";
        return "&" + t->tag + suffix;
    };
    String procs = table("_procs", methods, method_count);
    String places = table("_places", fields, field_count);
    String name = t->at->spelling(), unit = unit_name(t);
    out += linkage + "PsType<" + std::to_string(name.size() + 1) + ",PsClassData<" + std::to_string(unit.size() / 4 + 1) + ">> " + t->tag +
           "_info={nullptr,PS_VALUE_TYPE(" + data.extra + ",ps_unmanaged,void*){15," + std::to_string(name.size()) + "," + quoted(name) + ",{{" + t->vmt() + "," +
           (t->base ? type_cell(t->base) : String("nullptr")) + "," + data.props + "," + procs + "," + places + "," + std::to_string(data.own) + ",0," +
           std::to_string(data.total) + "},\"" + unit + "\"}}};\n";
    return out;
}

} // namespace Ftl::Pascal
