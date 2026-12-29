// MIT License, see LICENSE
#include "pascal/groups.h"

namespace Ftl::Pascal {

// Group small units so the cost of parsing the shared declarations stays
// bounded on large projects. Keep whole units together and use declaration
// counts that exclude private helpers, so adding one cannot move units.
static usize assign_groups(const Vec<Module*>& order, const Vec<Routine*>& functions) {
    UnorderedMap<Module*, usize> sizes;
    usize total = 0;
    for (auto* r : functions) {
        Module* m = r->scope ? r->scope->module : nullptr;
        if (!m || m->builtin || m->program || !r->body || r->implementation_only) continue;
        ++sizes[m];
        ++total;
    }
    Vec<Module*> units;
    for (auto* m : order) {
        if (m->builtin || m->program) continue;
        if (m->initialization || m->finalization) ++sizes[m];
        if (sizes[m]) units.push_back(m);
    }
    if (units.empty()) return 1;
    usize count = min(units.size(), max(usize{4}, (total + 511) / 512));
    Vec<usize> load(count);
    std::stable_sort(units.begin(), units.end(), [&](Module* a, Module* b) { return sizes[a] > sizes[b]; });
    for (auto* m : units) {
        auto* lightest = std::min_element(load.data(), load.data() + count);
        m->group = 1 + usize(lightest - load.data());
        *lightest += sizes[m];
    }
    return count + 1;
}

// Literal names are a fixed length and can only occur where one is used.
static void find_literals(StringView text, const StringMap<String>& known, OrderedMap<StringView, const String*>& used) {
    constexpr usize length = 4 + 24;
    for (usize i = 0; (i = text.find("LITERAL(ps_", i)) != StringView::npos;) {
        i += 8;
        auto it = known.find(String(text.substr(i, length)));
        if (it != known.end()) used.emplace(it->first, &it->second);
    }
}

String Translation::source(usize group) const {
    const String& storage = group ? imports : definitions;
    String out;
    out.reserve(64 + header.size() + declarations[group].size() + storage.size() + bodies[group].size());
    if (bodies.size() > 1)
        out += group ? "#define PS_IMPORT_RUNTIME 1\n" : "#define PS_IMPORT_RUNTIME 0\n";
    out += header;
    OrderedMap<StringView, const String*> used;
    find_literals(storage, literals, used);
    find_literals(bodies[group], literals, used);
    for (auto& [name, definition] : used) out += *definition;
    out += declarations[group];
    out += storage;
    out += bodies[group];
    return out;
}

Groups::Groups(Compiler& compiler, bool separate) : c(compiler) {
    usize n = separate ? assign_groups(c.order, c.functions) : 1;
    output.bodies.resize(n);
    output.declarations.resize(n);
    uses.resize(n);
    c.import_accessors = n > 1 && c.options.import_accessors;
    for (auto* m : c.order) {
        globals += c.emit_scope(m->exports, true, n > 1 ? &output.imports : nullptr);
        globals += c.emit_scope(m->impl, true, n > 1 ? &imports[m] : nullptr);
    }
}

bool Groups::local_prototype(const Routine* r) const {
    // Whether the definition is inline can change on a body-only edit.
    // Keep the prototype of a candidate with its callers in either case.
    return r->local_prototype() || (c.import_accessors && r->accessor_candidate());
}

void Groups::routine(Routine* r) {
    c.temporary = 0;
    c.active_module = r->scope ? r->scope->module : nullptr;
    usize group = c.active_module ? c.active_module->group : 0;
    c.inline_uses = &uses[group];
    if (uses.size() == 1) {
        output.bodies[group] += c.emit_routine(r);
        return;
    }
    // Bind once before deciding whether a previously unmarked routine is
    // cheap enough to import. Calls may refer to later accessor bodies.
    InlineBody body;
    struct RestoreUses {
        Compiler& c;
        Vec<Routine*>& uses;
        ~RestoreUses() { c.inline_uses = &uses; }
    } restore{c, uses[group]};
    c.inline_uses = &body.calls;
    body.text = c.emit_routine(r);
    if (local_prototype(r) || r->share_body()) uses[group].push_back(r);
    if (r->share_body()) inlines.emplace(r, std::move(body));
    else {
        output.bodies[group] += body.text;
        uses[group].insert(uses[group].end(), body.calls.begin(), body.calls.end());
    }
}

void Groups::begin_unit(Module* m, const String& entry) {
    c.active_module = m;
    c.temporary = 0;
    c.inline_uses = &uses[m->group];
    if (m->group) output.declarations[0] += "void " + entry + "();\n";
}

void Groups::import_bodies(usize group) {
    // Recursion and calls through several units are both possible. A private
    // out-of-line callee contributes its prototype alone.
    UnorderedSet<Routine*> seen;
    Vec<Routine*> dependencies;
    auto& pending = uses[group];
    for (usize k = 0; k < pending.size(); ++k) {
        auto* r = pending[k];
        if (!seen.insert(r).second) continue;
        if (local_prototype(r) || r->share_body()) dependencies.push_back(r);
        if (!r->share_body()) continue;
        const auto& body = inlines.at(r);
        output.bodies[group] += body.text;
        pending.insert(pending.end(), body.calls.begin(), body.calls.end());
    }
    pending = std::move(dependencies);
}

namespace groups {

// Only groups compiling the test depend on its final class interval.
static String class_tests(const Vec<Module*>& order, const UnorderedSet<Module*>* units = nullptr) {
    String out;
    UnorderedSet<Type*> seen;
    for (auto* m : order) {
        if (units && !units->contains(m)) continue;
        for (auto* t : m->class_tests) {
            if (!seen.insert(t).second) continue;
            out += "inline bool " + t->tag + "_is(PsObject* x){return ";
            if (t->class_count == 1) out += "ps_exact_class(x,&" + t->tag + "_vmt);}\n";
            else out += "ps_is(x," + std::to_string(t->class_id) + "," + std::to_string(t->class_count) + ");}\n";
        }
    }
    return out;
}

struct Types {
    UnorderedSet<Type*> seen;
    void add(Type* t) {
        if (!t || t->generic_owner || !seen.insert(t).second) return;
        add(t->base);
        add(t->index);
        add(t->meta);
        add(t->result);
        for (auto* f : t->fields) add(f->type);
        for (auto* i : t->interfaces) add(i);
        for (auto& p : t->params) add(p.type);
        for (auto* r : t->methods) signature(r);
    }
    void signature(Routine* r) {
        add(r->result);
        for (auto& p : r->params) add(p.type);
    }
    void include(Scope* scope) {
        for (auto& [name, s] : scope->names) {
            add(s->type);
            for (auto* sym = s; sym; sym = sym->overload) {
                if (sym->role == Role::Type) add(sym->type);
                if (sym->routine) signature(sym->routine);
            }
        }
    }
};

} // namespace groups

void Groups::declarations() {
    output.header += "\n#line 1 \"<Pascal declarations>\"\n";
    if (uses.size() == 1) {
        output.header += c.emit_types();
        output.header += groups::class_tests(c.order);
        for (auto* r : c.functions) output.header += c.prototype(r);
        return;
    }
    groups::Types shared;
    shared.include(&c.system);
    for (auto* m : c.order) shared.include(m->exports);
    output.header += c.emit_types(&shared.seen);

    // Print common prototypes once. External declarations have no body
    // scope, so ownership always comes from the declaring symbol.
    struct Prototype {
        Module* unit;
        Type* owner;
        String text;
    };
    Vec<Prototype> private_prototypes;
    for (auto* r : c.functions) {
        if (local_prototype(r)) continue;
        auto* m = r->sym ? r->sym->scope->module : nullptr;
        bool exported = r->owner ? shared.seen.contains(r->owner) : !m || r->sym->scope == m->exports;
        String decl = c.prototype(r);
        if (exported) output.header += decl;
        else if (!decl.empty()) private_prototypes.push_back({m, r->owner, std::move(decl)});
    }
    for (usize i = 0; i < uses.size(); ++i) {
        // The metadata object owns every type. Other groups need their own
        // units and the units of any imported inline bodies.
        UnorderedSet<Module*> units;
        for (auto* m : c.order) if (!i || m->group == i) units.insert(m);
        for (auto* r : uses[i]) {
            if (!r->share_body() && !r->local_prototype()) continue;
            if (r->scope && r->scope->module) units.insert(r->scope->module);
        }
        groups::Types selected = shared;
        for (auto* m : units)
            for (auto* t : m->type_uses) selected.add(t);
        for (auto& t : c.types)
            if (!t->module || units.contains(t->module)) selected.add(t.get());
        String& header = output.declarations[i];
        header += c.emit_types(&selected.seen, &shared.seen);
        header += groups::class_tests(c.order, &units);
        for (const auto& decl : private_prototypes)
            if (!decl.unit || units.contains(decl.unit) || selected.seen.contains(decl.owner)) header += decl.text;
        // Interface tables can reference a method even before the first
        // routine body. Put their prototypes after types and before storage.
        for (auto* r : uses[i])
            if (local_prototype(r)) header += c.prototype(r);
        if (i) for (auto* m : c.order)
            if (units.contains(m)) header += imports[m];
    }
}

void Groups::finish() {
    c.active_module = nullptr;
    c.inline_uses = &uses[0];
    c.number_classes();
    output.definitions = c.emit_vtables();
    c.inline_uses = nullptr;
    if (uses.size() > 1)
        for (usize i = 0; i < uses.size(); ++i) import_bodies(i);
    declarations();
    output.definitions += globals;
    output.literals = std::move(c.literals);
}

} // namespace Ftl::Pascal
