// MIT License, see LICENSE
#include "pascal/groups.h"
#include "support/parallel.h"

namespace Ftl::Pascal {

// Object cache keys cover local tokens, visible declarations and imports.
// Include line numbers only when emitting source locations.

Hash128 Groups::hash(Range range, Vec<Range> skip) const {
    std::sort(skip.begin(), skip.end(), [](const Range& a, const Range& b) { return a.begin < b.begin; });
    auto gap = skip.begin();
    Hasher h;
    Mode mode;
    u64 mode_key = mode.key();
    for (At at = range.begin; at < range.end; ++at) {
        for (; gap != skip.end() && gap->begin <= at; ++gap) at = max(at, gap->end);
        if (at >= range.end) break;
        if (std::memcmp(&at->mode, &mode, sizeof mode)) {
            mode = at->mode;
            mode_key = mode.key();
        }
        h.add_u64(at->word->hash ^ (mode_key + u64(at->kind) * 0x9e3779b97f4a7c15 + at->escaped + 2 * at->wide_text));
        if (c.options.source_lines) h.add_u64(at->line);
    }
    return h.finish();
}

void Groups::hash_units() {
    usize tokens = 0;
    for (auto* m : c.order) units.try_emplace(m), tokens += m->tokens.size();
    parallel_for(iota_order(c.order.size()), tokens * 4 * work_ns, [&](u32 i) {
        Module* m = c.order[i];
        Unit& unit = units.at(m);
        At begin = m->tokens.data(), end = begin + m->tokens.size();
        At middle = m->program ? begin : m->implementation;
        Vec<Range> headers, routines = m->routines;
        for (auto& [range, name] : m->exported) headers.push_back(range), routines.push_back(range);
        std::sort(routines.begin(), routines.end(), [](const Range& a, const Range& b) { return a.begin < b.begin; });
        usize before = 0;
        At last = begin;
        for (const Range& r : routines) {
            unit.gaps.push_back({r.begin, before});
            if (r.end > last) before += usize(r.end - max(r.begin, last)), last = r.end;
        }
        // Moving a header across a type or constant declaration can change name lookup.
        for (const Range& range : headers) {
            Hash128 text = hash(range);
            unit.exported.push_back(Hasher().add_u64(text.lo).add_u64(text.hi).add_u64(unit.place(begin, range.begin)).finish());
        }
        unit.interface = hash({begin, middle}, std::move(headers));
        unit.implementation = hash({middle, end});
        // Importers track private routines and bodies separately.
        Vec<Range> bodies = m->routines;
        if (m->initialization) bodies.push_back(m->initialization);
        if (m->finalization) bodies.push_back(m->finalization);
        unit.declarations = hash({middle, end}, std::move(bodies));
        UnorderedSet<const Lexeme*> words;
        for (const Token& t : m->tokens) {
            unit.delphi_order |= t.mode.delphi_order;
            if (t.kind == TK::Id && words.insert(t.word->folded).second) unit.words.push_back(t.word->folded);
        }
    });
    hash_contracts();
}

// Hash implementation details that affect code generation at call sites.
void Groups::hash_contracts() {
    for (usize i = 0; i < known_functions; ++i) {
        const Routine* r = c.functions[i];
        auto* m = r->sym && r->sym->scope ? r->sym->scope->module : nullptr; // external routines have no body scope
        if (!m || m->builtin || r->nested || r->specialization_depth) continue;
        // A + B can call Add without naming it.
        const Lexeme* name = nullptr;
        if (!r->owner) {
            if (r->operation.empty()) name = r->at->word->folded;
            else units.at(m).operators.push_back(r);
        }
        bool diverges = never_returns(r);
        if (r->external_name.empty() && !r->inline_hint && !r->no_inline && !diverges && r->convention == Convention::Default) continue;
        Hash128& all = units.at(m).contracts[name];
        Hasher h;
        h.add_u64(all.lo).add_u64(all.hi).field(r->name).field(r->external_name).field(r->library);
        h.add_u64(r->external + 2 * r->inline_hint + 4 * r->no_inline + 8 * diverges).add_u64(u64(r->convention));
        all = h.finish();
    }
}

// Count preceding tokens outside routine ranges.
usize Groups::Unit::place(At begin, At at) const {
    auto gap = std::partition_point(gaps.begin(), gaps.end(), [&](const Gap& g) { return g.at < at; });
    if (gap == gaps.end() || gap->at != at) return 0; // written elsewhere, inside a class
    return usize(at - begin) - gap->before;
}

// Overload resolution and default arguments depend on which declarations
// are visible in the original unit. Include matching headers from both
// scopes and all operators, which bypass name lookup.
Hash128 Groups::hash(Routine* r) const {
    Hasher h;
    Hash128 text = hash(r->source);
    h.add_u64(text.lo).add_u64(text.hi).add_u64(r->initializer_ref);
    auto* m = module_of(r);
    auto add = [&](Hash128 x) { h.add_u64(x.lo).add_u64(x.hi); };
    if (m) {
        const Unit& unit = hashes(m);
        At begin = m->tokens.data();
        h.add_u64(unit.place(begin, r->source.begin));
        auto declared = [&](const Routine* x) {
            add(hash(x->header));
            h.add_u64(x->sym->declared_at <= r->binding_limit).add_u64(unit.place(begin, x->header.begin));
            // Delphi order can depend on which function comes first.
            if (unit.delphi_order && x->body && x->saves_selector()) h.add_u64(x->body.begin < r->body.begin);
        };
        for (auto* x : unit.operators) declared(x);
        if (auto it = unit.contracts.find(nullptr); it != unit.contracts.end()) add(it->second);
        for (At at = r->source.begin; at < r->source.end; ++at) {
            if (at->kind != TK::Id) continue;
            if (auto it = unit.contracts.find(at->word->folded); it != unit.contracts.end()) add(it->second);
            for (const Scope* scope : {m->impl, m->exports}) {
                auto it = scope->names.find(at->text());
                if (it == scope->names.end()) continue;
                for (auto* s = it->second; s; s = s->overload) {
                    if (s->routine && s->routine != r) declared(s->routine);
                    else h.add_u64(s->declared_at <= r->binding_limit);
                }
            }
        }
    }
    return h.finish();
}

// Sum the hashes to ignore pointer-dependent iteration order.
template<class F> void Groups::add_contracts(Hasher& h, const Unit& unit, F&& relevant) {
    u64 lo = 0, hi = 0;
    for (const auto& [name, contract] : unit.contracts)
        if (!name || relevant(name)) lo += contract.lo, hi += contract.hi;
    h.add_u64(lo).add_u64(hi);
}

// Generic bodies can depend on the entire defining unit.
Hash128 Groups::own(Module* m) const {
    const Unit& unit = hashes(m);
    Hasher h;
    auto add = [&](Hash128 x) { h.add_u64(x.lo).add_u64(x.hi); };
    add(unit.interface);
    for (Hash128 x : unit.exported) add(x);
    add(unit.implementation);
    return h.finish();
}

// Follow transitive interface dependencies. Filter routine headers by
// identifiers in this unit, but always include operators.
Hash128 Groups::visible(Module* unit) {
    if (auto it = visible_.find(unit); it != visible_.end()) return it->second;
    Vec<Module*> found;
    UnorderedSet<Module*> seen;
    auto add = [&](Scope* scope) {
        for (const auto& use : scope->uses)
            if (seen.insert(use.unit).second) found.push_back(use.unit);
    };
    add(unit->exports);
    add(unit->impl);
    for (usize i = 0; i < found.size(); ++i) add(found[i]->exports);
    ++query;
    const Unit& caller = hashes(unit);
    for (auto* word : caller.words) word->mentioned = query;
    Hasher h;
    for (auto* m : found) {
        const auto& hashed = hashes(m);
        h.field(m->name).add_u64(hashed.interface.lo).add_u64(hashed.interface.hi);
        // Reordering a uses clause can reverse two units that use each other.
        if (caller.delphi_order) h.add_u64(m->place < unit->place);
        for (usize i = 0; i < m->exported.size(); ++i) {
            auto* name = m->exported[i].name;
            if (name && name->mentioned != query) continue;
            h.add_u64(hashed.exported[i].lo).add_u64(hashed.exported[i].hi);
        }
        add_contracts(h, hashed, [&](const Lexeme* name) { return name->mentioned == query; });
    }
    return visible_[unit] = h.finish();
}

String Groups::result(Routine* r) const {
    auto it = inlines.find(r);
    if (!r->share_body() || it == inlines.end()) return "-";
    return Hasher().add(it->second.text).finish().hex();
}

// Objects define late specializations and reference known ones. A new
// declaration in another unit can change which definition to emit.
String Groups::instances(const Mentions& used) const {
    OrderedMap<String, char> found;
    for (const auto& g : c.generics)
        for (const auto& instance : g->instances)
            if (!known_instances.contains(instance->names.prefix)) found.emplace(instance->names.prefix, 'L');
    // The prefix ends in a 16-digit argument hash between underscores.
    constexpr usize suffix = 18;
    if (!known_instances.empty())
        for (StringView name : used.all())
            for (usize i = name.find('_'); i != StringView::npos && i + suffix <= name.size(); i = name.find('_', i + 1)) {
                if (name[i + suffix - 1] != '_') continue;
                String prefix(name.substr(0, i + suffix));
                if (known_instances.contains(prefix)) found.emplace(std::move(prefix), 'K');
            }
    String out;
    for (const auto& [prefix, kind] : found) out += String(1, kind) + " " + prefix + " -\n";
    return out;
}

static String class_range(const Type* t) { return std::to_string(t->class_id) + "+" + std::to_string(t->class_count); }

String Groups::imported(const Vec<Routine*>& uses) {
    String out;
    auto line = [&](char kind, const String& name, const String& value) {
        out += kind;
        out += " " + name + " " + value + "\n";
    };
    UnorderedSet<Module*> bodies, generic;
    for (auto* r : uses) {
        line('R', r->cpp, hash(r).hex() + " " + result(r));
        if (r->share_body() || r->saves_selector()) bodies.insert(module_of(r));
    }
    for (usize i = known_functions; i < c.functions.size(); ++i)
        if (auto* m = module_of(c.functions[i])) generic.insert(m);
    UnorderedSet<const Type*> tested;
    for (auto* m : c.order) {
        if (bodies.contains(m)) line('D', m->name, hashes(m).declarations.hex() + visible(m).hex());
        if (generic.contains(m)) line('G', m->name, own(m).hex() + visible(m).hex());
        for (auto* t : m->class_tests)
            if (t->class_count && tested.insert(t).second) line('C', t->tag, class_range(t));
    }
    return out;
}

bool Groups::unchanged(const String& imports) {
    if (by_name.empty()) {
        for (usize i = 0; i < known_functions; ++i) by_name.emplace(c.functions[i]->cpp, c.functions[i]);
        for (usize i = 0; i < known_types; ++i)
            if (auto* t = c.types[i].get(); t->kind == Kind::Class) classes.emplace(t->tag, t);
        for (auto* m : c.order) unit_names.emplace(m->name, m);
    }
    StringView rest = imports;
    while (!rest.empty()) {
        StringView line = rest.substr(0, rest.find('\n'));
        rest.remove_prefix(min(line.size() + 1, rest.size()));
        usize space = line.find(' ', 2);
        if (line.size() < 4 || space == StringView::npos) return false;
        char kind = line[0];
        String name(line.substr(2, space - 2));
        StringView value = line.substr(space + 1);
        if (kind == 'R') {
            auto it = by_name.find(name);
            if (it == by_name.end() || !it->second->body) return false;
            Routine* r = it->second;
            StringView before = value.substr(0, 32);
            if (hash(r).hex() == before) continue;
            // A changed body may still produce the same inline code or remain too large to copy.
            if (r->inline_hint || !importable(r)) return false;
            examine(r);
            if (value.size() < 34 || result(r) != value.substr(33)) return false;
        } else if (kind == 'D' || kind == 'G') {
            auto it = unit_names.find(name);
            if (it == unit_names.end()) return false;
            Module* m = it->second;
            if ((kind == 'D' ? hashes(m).declarations : own(m)).hex() + visible(m).hex() != value) return false;
        } else if (kind == 'K' || kind == 'L') {
            if (known_instances.contains(name) != (kind == 'K')) return false;
        } else if (kind == 'C') {
            auto it = classes.find(name);
            if (it == classes.end() || class_range(it->second) != value) return false;
        } else return false;
    }
    return true;
}

// Specialized methods depend on the units defining their type arguments,
// even if the generic's unit doesn't import them.
void Groups::add_specializations(Hasher& h, usize group) {
    Vec<String> names;
    UnorderedSet<const Module*> from;
    UnorderedSet<const Type*> seen;
    auto walk = [&](auto& self, const Type* t) -> void {
        if (!t || !seen.insert(t).second) return;
        from.insert(t->module);
        for (auto* x : {t->base, t->index, t->result, t->alias_of}) self(self, x);
        for (const Param& p : t->params) self(self, p.type);
        if (t->instance)
            for (const auto& a : t->instance->arguments) self(self, a.type);
    };
    for (usize i = 0; i < known_generics; ++i) {
        const Generic& g = *c.generics[i];
        if (!g.module || g.module->group != group) continue;
        for (const auto& instance : g.instances) {
            names.push_back(instance->names.prefix);
            for (const auto& a : instance->arguments) walk(walk, a.type);
        }
    }
    std::sort(names.begin(), names.end());
    for (const String& name : names) h.field(name);
    auto add = [&](Hash128 x) { h.add_u64(x.lo).add_u64(x.hi); };
    for (auto* m : c.order) {
        if (m->group == group || !from.contains(m)) continue;
        const auto& unit = hashes(m);
        h.field(m->name);
        add(unit.interface);
        for (Hash128 x : unit.exported) add(x);
        add_contracts(h, unit, [](const Lexeme*) { return true; });
        add(unit.declarations);
        add(visible(m));
    }
}

String Groups::key(usize group, const String& imports) {
    if (!unchanged(imports)) return {};
    Hasher h;
    auto add = [&](Hash128 x) { h.add_u64(x.lo).add_u64(x.hi); };
    h.field("ftlpas group 1").add_u64(count()).add_u64(group).add_u64(c.import_accessors);
    h.add_u64(c.dynamic_classes).add_u64(c.options.check_nil).add_u64(reads_heap_status())
     .add_u64(c.describes_classes()).add_u64(c.units.contains("rtti")).add_u64(c.uses_variants()).add_u64(needs_value_ops());
    for (auto* m : c.order) {
        const auto& unit = hashes(m);
        if (m->group == group) {
            h.field(m->name);
            add(unit.interface);
            for (Hash128 x : unit.exported) add(x);
            add(unit.implementation);
            add(visible(m));
        }
    }
    add_specializations(h, group);
    if (!group) {
        // Hash emitted storage so unrelated private edits don't invalidate group zero.
        Compiler::WrittenTypes written;
        String types = c.emit_types(nullptr, known_types, written);
        h.field(types).field(root().metadata).field(root().storage);
        // RTTI references keep the same name when the underlying type changes.
        // Follow them through properties and containers to their definitions.
        Compiler::UsedTypeInfos described;
        Mentions used;
        auto references = [&](StringView text) {
            used.scan(text);
            c.declare_type_infos(text, described);
        };
        references(types);
        references(root().metadata);
        references(root().storage);
        for (auto* m : c.order) {
            h.field(m->name).add_u64(bool(m->initialization) + 2 * bool(m->finalization) + 4 * generic_units.contains(m));
            for (auto* r : m->class_inits) h.field(r->cpp);
            // Global records with lifetime operators are constructed at
            // startup. Their storage declaration omits the initial value.
            for (Scope* scope : {m->exports, m->impl})
                for (auto* v : scope->vars)
                    if (v->type->custom_lifetime) {
                        String start = c.start_variable(v);
                        h.field(start);
                        references(start);
                    }
        }
        if (!described.empty()) h.field(c.define_type_infos(described));
        for (auto* r : c.functions)
            if (!local_prototype(r) && used.contains(r->cpp)) h.field(c.prototype(r));
        for (const auto& r : c.resources) h.field(r.type).field(r.name).add_u64(r.language).field(r.data);
    }
    h.field(imports);
    return h.finish().hex();
}

} // namespace Ftl::Pascal
