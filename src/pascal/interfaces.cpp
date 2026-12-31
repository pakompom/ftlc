// MIT License, see LICENSE
#include "pascal/declarations.h"

// Interface values store object pointers. Class tables map each interface
// to method slots or, for delegated interfaces, a property getter.
namespace Ftl::Pascal {

namespace decl {

String interface_guid(Parser& p, bool raw) {
    At at = p.pos;
    Expr id = p.constant_value();
    // CORBA identifiers are arbitrary strings. Preserve case for GetInterfaceByStr.
    if (!id.literal || (raw ? id.text.empty() : guid_text(id.text).empty()))
        error(*at, "expected interface GUID of the form '{xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}'");
    return id.text;
}

static bool listed(const Type* t, const Type* iface) {
    return std::ranges::find(t->interfaces, iface) != t->interfaces.end();
}

static Type* listed_interface(Parser& p, Type* t) {
    At at = p.pos;
    Type* iface = p.parse_type();
    if (iface->kind != Kind::Interface) error(*at, "expected an interface");
    if (!listed(t, iface)) error(*at, "'" + display_type(t) + "' does not list the interface '" + display_type(iface) + "'");
    return iface;
}

// Explicit method resolution, e.g. procedure IStream.Read = ReadBlock;
bool method_resolution(Parser& p, Type* t) {
    if (t->kind != Kind::Class || p.pos->kind != TK::Id || (!p.is("procedure") && !p.is("function"))) return false;
    // Only a resolution has a "=" before the parameters or the result type.
    int n = 1;
    for (; p.peek(n) != "="; ++n)
        if (StringView token = p.peek(n); token.empty() || token == "(" || token == ":" || token == ";") return false;
    --n;
    if (n < 3 || p.peek(n - 1) != ".") return false;
    p.next();
    // Split the method name from the qualified interface name.
    Parser name(p.c, p.scope, p.pos, p.pos + n - 2);
    name.binding_limit = p.binding_limit;
    Type* iface = listed_interface(name, t);
    for (auto& d : t->delegations)
        if (d.iface == iface) error(*p.pos, "a property already implements this interface", d.property->at, "property declared here");
    p.pos = name.end;
    p.expect(".");
    At method = p.ident();
    p.expect("=");
    At target = p.ident();
    p.expect(";");
    if (!iface->member(method->text()))
        error(*method, "unknown method '" + method->spelling() + "' of interface '" + display_type(iface) + "'");
    t->resolutions.push_back({iface, method->text(), target});
    return true;
}

// "property P: IFoo read F implements IFoo;"
void implements(Parser& p, Type* t, Symbol* prop) {
    do {
        At at = p.pos;
        Type* iface = listed_interface(p, t);
        if (prop->reader.empty() || !prop->indices.empty() || prop->fixed_index)
            error(*at, "a property that implements an interface must be readable and have no index");
        if (!inherits(prop->type, iface))
            error(*at, "type '" + display_type(prop->type) + "' does not implement '" + display_type(iface) + "'");
        for (auto& d : t->delegations)
            if (d.iface == iface) error(*at, "another property implements this interface", d.property->at, "property declared here");
        for (auto& r : t->resolutions)
            if (r.iface == iface) error(*at, "a method resolution already implements this interface", r.target, "resolved here");
        t->delegations.push_back({iface, prop});
    } while (p.take(","));
}

} // namespace decl

String guid_text(StringView text) {
    String guid = fold(text);
    if (guid.size() != 38 || guid.front() != '{' || guid.back() != '}') return {};
    for (usize i = 1; i < 37; ++i) {
        char c = guid[i];
        bool dash = i == 9 || i == 14 || i == 19 || i == 24;
        if (dash ? c != '-' : !(('0' <= c && c <= '9') || ('a' <= c && c <= 'f'))) return {};
    }
    return guid;
}

// TGUID stores the first three fields in little-endian order.
String guid_bytes(const String& guid) {
    static constexpr int order[16] = {7, 5, 3, 1, 12, 10, 17, 15, 20, 22, 25, 27, 29, 31, 33, 35};
    String out;
    for (int at : order) {
        if (guid.empty()) return "0";
        if (!out.empty()) out += ",";
        out += "0x" + guid.substr(at, 2);
    }
    return out;
}

// An interface name in an expression denotes a GUID or a CORBA string ID.
Expr Compiler::interface_value(Type* iface, At at) {
    if (iface->guid.empty()) error(*at, "interface '" + display_type(iface) + "' has no GUID");
    if (!iface->raw_interface) return guid_value(iface->guid);
    Expr name = text(iface->guid);
    name.typed_text = true; // CORBA IDs remain strings even in GUID format
    return name;
}

Expr Compiler::guid_value(const String& guid) {
    Expr e(b.guid, cpp::call("std::bit_cast<" + b.guid->cpp + ">", {"PsGuid{" + guid_bytes(guid) + "}"}));
    e.static_value = true;
    return e;
}

Code Parser::keep(Code value, const Type* t, At at) {
    if (constant_context) error(*at, "expected a constant expression");
    if (!proc) return value;
    // Release in reverse statement order, with each value released before
    // its operands.
    auto& held = proc->held;
    auto slot = held.end();
    while (slot != held.begin() && cpp::any_part(value, [&](Code part) { return cpp::is(part, slot[-1].name); })) --slot;
    Code name = fresh("held");
    auto declare = [&](String type) { held.insert(slot, {std::move(type), String(cpp::leaf(name))}); };
    if (t->kind == Kind::Interface && !t->raw_interface) {
        declare("PsHeld");
        return cpp::kept(cpp::call("ps_hold", {name, value}));
    }
    if (t->observable()) {
        declare("PsKept<" + t->cpp + ">");
        // In a loop, this releases the previous value first.
        return cpp::kept(cpp::acting(cpp::splice(Level::Primary, {name, ".fill(new(", name, ".clear())" + t->cpp + "(", value, "))"})));
    }
    declare(t->cpp);
    return cpp::kept(cpp::call("ps_keep", {name, value}));
}

Expr Parser::hold(Expr e) {
    if (!e.releases) return e;
    e.releases = false;
    e.kept = true;
    e.code = keep(e.code, e.type, e.origin ? e.origin : pos);
    return e;
}

namespace objects {

static String slot(Routine* r) {
    if (r->slot >= 0) return "{nullptr," + std::to_string(r->slot) + "}";
    String address = "&" + r->cpp;
    if (r->external) {
        // The signature selects an instance of a runtime template.
        String signature = r->result->cpp + "(*)(PsObject*";
        for (auto& param : r->params) signature += "," + param_type(param);
        address = "static_cast<" + signature + ")>(" + address + ")";
    }
    return "{(PsCode)" + address + ",-1}";
}

// Continue lookup in ancestors only for overloaded methods or absent names.
static Routine* implementation(Type* t, const String& name, Routine* method) {
    for (Type* level = t; level; level = level->base) {
        auto* first = level->members->local(name);
        for (auto* s = first; s; s = s->overload)
            if (s->routine && same_signature(method, s->routine) && t->members->accessible(s, t)) return s->routine;
        if (first && !(first->routine && first->routine->is_overload)) break;
    }
    return nullptr;
}

static Routine* implementation(Type* t, Type* iface, Routine* method) {
    At at = nullptr;
    for (auto& r : t->resolutions)
        if (r.iface == iface && r.method == method->name) {
            if (auto* found = implementation(t, r.target->text(), method)) return found;
            // The resolution may target an inherited method.
            if (method->owner == iface) at = r.target;
        }
    if (at) error(*at, "'" + at->spelling() + "' does not match the interface method", method->at, "method declared here");
    if (auto* found = implementation(t, method->name, method)) return found;
    error(*t->at, "missing interface method '" + method->at->spelling() + "'", method->at, "method declared here");
}

// Inherited interfaces need dispatch tables. Only explicitly listed
// interfaces participate in queries.
String interface_tables(Compiler& c, Type* t, const String& linkage) {
    if (t->interfaces.empty()) return {};
    String tables, entries;
    UnorderedSet<Type*> seen;
    auto methods = [&](Type* iface, Type* level) {
        String name = t->tag + "_as_" + level->tag;
        tables += linkage + "PsInterfaceSlot " + name + "[] = {";
        for (auto* method : level->methods) {
            Routine* r = implementation(t, iface, method);
            // The table may be the only reference to an inline method.
            if (r->slot < 0) c.reference(r);
            tables += slot(r) + ",";
        }
        if (level->methods.empty()) tables += "{nullptr,-1}";
        tables += "};\n";
        return name;
    };
    auto add = [&](Type* iface, const String& table, const String& supply, bool found) {
        entries += "{" + iface->interface_id() + "," + table + "," + supply + "," + (found ? "true" : "false") + "},";
    };
    for (auto* iface : t->interfaces) {
        if (iface->kind != Kind::Interface) error(*t->at, "expected an interface");
        seen.insert(iface);
        auto d = std::ranges::find(t->delegations, iface, &Type::Delegation::iface);
        if (d == t->delegations.end()) {
            add(iface, methods(iface, iface), "nullptr", true);
            continue;
        }
        String name = t->tag + "_gives_" + iface->tag;
        tables += linkage + "void " + name + "(PsObject* self,void* out){*(" + iface->cpp + "*)out=" +
                  cpp::text(Scheduler(c.temporary, false).lower(c.read_property(t, cpp::cast(t, cpp::name("self")), d->property, iface))) + ";}\n";
        add(iface, "nullptr", name, true);
    }
    for (auto* iface : t->interfaces) {
        if (std::ranges::contains(t->delegations, iface, &Type::Delegation::iface)) continue;
        for (auto* i = iface->base; i; i = i->base) {
            if (seen.insert(i).second) add(i, methods(iface, i), "nullptr", false);
            // Delegating a base interface still requires implementations for derived calls.
            else if (std::ranges::contains(t->delegations, i, &Type::Delegation::iface))
                for (auto* method : i->methods) implementation(t, iface, method);
        }
    }
    return tables + linkage + "PsInterfaceTable " + t->tag + "_interfaces[] = {" + entries + "{nullptr,nullptr,nullptr,false}};\n";
}

// Omit the table for the default TInterfacedObject implementation.
String counting_table(Type* t, Type* root) {
    for (Type* owner = t; owner; owner = owner->base) {
        // All COM interfaces on an object share its reference-counting methods.
        Type* iface = nullptr;
        for (auto* i : owner->interfaces)
            if (!i->raw_interface && (!iface || i == root)) iface = i;
        if (!iface) continue;
        String code;
        bool standard = true;
        for (auto* method : root->methods) {
            Routine* r = implementation(owner, iface, method);
            standard &= r->external;
            code += slot(r) + ",";
        }
        return standard ? String() : code;
    }
    return {};
}

} // namespace objects

} // namespace Ftl::Pascal
