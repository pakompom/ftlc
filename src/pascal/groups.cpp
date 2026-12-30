// MIT License, see LICENSE
#include "pascal/groups.h"
#include "support/diag.h"
#include "support/parallel.h"

namespace Ftl::Pascal {

// Group small units so the cost of parsing the shared declarations stays
// bounded on large projects. Any unit that changes places rebuilds two
// groups, and one move causes others. Rounded sizes keep nearly every edit
// from moving any, and all small units count the same.
static usize assign_groups(const Vec<Module*>& order, const Vec<Routine*>& functions) {
    UnorderedMap<Module*, usize> sizes;
    for (auto* r : functions) {
        Module* m = r->scope ? r->scope->module : nullptr;
        if (!m || m->builtin || m->program || !r->body || r->implementation_only) continue;
        ++sizes[m];
    }
    Vec<Module*> units;
    usize total = 0;
    for (auto* m : order) {
        if (m->builtin || m->program) continue;
        if (m->initialization || m->finalization) ++sizes[m];
        usize& size = sizes[m];
        if (!size) continue;
        usize step = 16;
        while (step * 2 <= size) step *= 2;
        size = size > step && size - step > step / 2 ? step * 2 : step;
        total += size;
        units.push_back(m);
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

static bool word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

bool mentions(StringView code, StringView name) {
    for (usize i = 0; (i = code.find(name, i)) != StringView::npos; ++i) {
        usize after = i + name.size();
        if ((!i || !word(code[i - 1])) && (after == code.size() || !word(code[after]))) return true;
    }
    return false;
}

void Mentions::scan(StringView text) {
    for (usize i = 0; i < text.size();) {
        if (!word(text[i])) {
            ++i;
            continue;
        }
        usize begin = i;
        while (i < text.size() && word(text[i])) ++i;
        if (text[begin] == 'u') names.insert(text.substr(begin, i - begin));
    }
}

static Module* module_of(const Routine* r) { return r->scope ? r->scope->module : nullptr; }

Groups::Groups(Compiler& compiler, bool separate) : c(compiler), whole(!separate) {
    members.resize(separate ? assign_groups(c.order, c.functions) : 1);
    for (auto* r : c.functions) {
        auto* m = module_of(r);
        members[m ? m->group : 0].push_back(r);
    }
    known_types = c.types.size();
    known_functions = c.functions.size();
    known_generics = c.generics.size();
    for (u32 i = 0; i < known_functions; ++i) c.functions[i]->order = i;
    for (const auto& g : c.generics) {
        generic_units.insert(g->module);
        for (const auto& instance : g->instances) known_instances.insert(instance->names.prefix);
    }
    c.groups = this;
    c.dynamic_classes = separate && !c.generics.empty();
    c.import_accessors = count() > 1 && c.options.import_accessors;
    // Other groups compile class tests against these numbers. Only a whole
    // program can wait for the classes that its bodies specialize.
    if (!separate) return;
    c.number_classes();
    hash_units(); // here once, rather than in each worker process
}

// Counting costs every allocation, so only do it for programs that look.
bool Groups::reads_heap_status() const { return c.scanner.words.has_identifier("getfpcheapstatus"); }

usize Groups::weight(usize group) const {
    usize n = 0;
    for (auto* m : c.order)
        if (m->group == group) n += m->tokens.size();
    return n;
}

bool Groups::local_prototype(const Routine* r) const {
    // Whether the definition is inline can change on a body-only edit.
    // Keep the prototype of a candidate with its callers in either case.
    return r->local_prototype() || (c.import_accessors && r->accessor_candidate());
}

bool Groups::importable(const Routine* r) const {
    return r->body && !r->no_inline && (r->inline_hint || (c.import_accessors && r->accessor_candidate()));
}

void Groups::bind(Routine* r, Body& out) {
    if (!bound.insert(r).second) return;
    Scoped restore(c);
    c.temporary = 0;
    c.active_module = module_of(r);
    c.method_depth = r->specialization_depth;
    c.current_order = r->order;
    LocalNames names(c, r->cpp + "_b");
    // Whether a routine is cheap enough to import is only known afterwards.
    Body body;
    c.inline_uses = &body.calls;
    body.text = c.emit_routine(r);
    if (!whole && r->share_body()) {
        inlines.emplace(r, std::move(body));
        out.calls.push_back(r);
        return;
    }
    out.text += body.text;
    out.calls.insert(out.calls.end(), body.calls.begin(), body.calls.end());
}

// Bind a body that belongs to another group to see if it can be copied.
// That group reports its diagnostics, and binds it again to do so if this
// process goes on to translate it.
void Groups::examine(Routine* r) {
    if (!bound.contains(r)) quiet.insert(r);
    Quiet no_diagnostics;
    Body ignored;
    try { bind(r, ignored); }
    catch (const Error&) {}
}

// This binds more types and routines, so it comes after everything else that
// a group does.
void Groups::check_unused_generics(usize group) {
    for (usize i = 0; i < known_generics; ++i) {
        Generic* g = c.generics[i].get();
        // Generics of the System unit have no module.
        if (!g->module || g->module->builtin || g->module->group != group || !g->instances.empty()) continue;
        usize first = c.functions.size();
        if (!c.try_generic(g)) continue;
        for (usize k = first; k < c.functions.size(); ++k) examine(c.functions[k]);
    }
    if (diag_errors()) diag_finish();
}

void Groups::prepare(Routine* r) {
    auto* m = module_of(r);
    if (output && (!m || m->group == current)) bind(r, *output);
    else examine(r);
}

namespace groups {

struct Types {
    UnorderedSet<Type*> seen;
    void add(Type* t) {
        if (!t || !seen.insert(t).second) return;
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

// Copy the definitions of the literals that a group's text refers to.
static String literals(const StringMap<String>& known, InitList<StringView> texts) {
    constexpr usize length = 4 + 24; // see literal_name
    OrderedMap<StringView, const String*> used;
    for (StringView text : texts)
        for (usize i = 0; (i = text.find("LITERAL(ps_", i)) != StringView::npos;) {
            i += 8;
            auto it = known.find(String(text.substr(i, length)));
            if (it != known.end()) used.emplace(it->first, &it->second);
        }
    String out;
    for (auto& [name, definition] : used) out += *definition;
    return out;
}

static String unit_block(Compiler& compiler, Module* m, Range range, const String& name) {
    Parser p(compiler, m->impl, range);
    Routine main;
    main.main = true;
    main.result = compiler.b.nothing;
    main.scope = m->impl;
    main.cpp = name;
    p.proc = &main;
    LocalNames names(compiler, name + "_");
    String body = p.statement_list();
    if (!p.done()) p.fail("unexpected input in unit or program body");
    String held;
    for (const String& slot : main.held) held += "PsHeld " + slot + ";\n";
    return "void " + name + "(){\n" + compiler.boxes(&main) + held + "{\n" + body + "}\nps_return:return;\n}\n";
}

} // namespace groups

// Translate the initialization and finalization blocks of this group's
// units. Group zero also gets the code that runs all of them in order.
String Groups::startup(usize group, Body& out) {
    String run;
    Scoped restore(c);
    c.inline_uses = &out.calls;
    for (auto* m : c.order) {
        auto block = [&](Range range, const String& name) {
            if (m->group != group) {
                if (!group) out.text += "void " + name + "();\n";
                return;
            }
            Scoped restore(c);
            c.active_module = m;
            c.temporary = 0;
            c.current_order = UINT32_MAX;
            try { out.text += groups::unit_block(c, m, range, name); }
            catch (const Error&) {}
        };
        String finish;
        if (m->finalization) {
            finish = m->prefix + "_fini";
            block(m->finalization, finish);
        }
        // Finalize a unit's owned globals immediately after its explicit
        // finalization, before shutting down dependencies. The program's
        // globals are already live when its main block starts.
        if (!group)
            for (Scope* scope : {m->exports, m->impl})
                for (auto* v : scope->vars) run += c.start_variable(v);
        String cleanup;
        for (auto* r : m->class_inits)
            if (r->destructor) cleanup = r->cpp + "();\n" + cleanup;
            else run += r->cpp + "();\n";
        if (generic_units.contains(m)) {
            cleanup = "ps_run_late_classes(" + unit_id(m) + ",true);\n" + cleanup;
            run += "ps_run_late_classes(" + unit_id(m) + ",false);\n";
        }
        if (group) cleanup.clear();
        if (!group)
            for (Scope* scope : {m->exports, m->impl})
                for (auto* v : scope->vars)
                    cleanup += c.finish_variable(v);
        if (!cleanup.empty()) {
            if (!finish.empty()) cleanup = finish + "();\n" + cleanup;
            finish = m->prefix + "_clear";
            out.text += "static void " + finish + "(){\n" + cleanup + "}\n";
        }
        if (!finish.empty()) finish = "ps_finish[ps_finish_count++] = &" + finish + ";\n";
        if (m->program) run += finish;
        if (m->initialization) {
            block(m->initialization, m->prefix + "_init");
            run += m->prefix + "_init();\n";
        }
        if (!m->program) run += finish;
    }
    return run;
}

UnorderedSet<Module*> Groups::sources(usize group, const Vec<Routine*>& uses) const {
    UnorderedSet<Module*> from;
    for (auto* m : c.order) if (!group || m->group == group) from.insert(m);
    for (auto* r : uses)
        if (r->share_body() || r->local_prototype()) from.insert(module_of(r));
    for (usize i = known_functions; i < c.functions.size(); ++i) from.insert(module_of(c.functions[i]));
    from.erase(nullptr);
    return from;
}

// Types and prototypes. Exported ones are the same in every group. Private
// ones only accompany the units whose code this group contains.
String Groups::declarations(usize group, const Vec<Routine*>& uses, const UnorderedSet<Module*>& from, Mentions& used) {
    String out = "\n#line 1 \"<Pascal declarations>\"\n";
    groups::Types shared, selected;
    if (!whole) {
        shared.include(&c.system);
        for (auto* m : c.order) shared.include(m->exports);
        selected = shared;
        for (auto* m : from)
            for (auto* t : m->type_uses) selected.add(t);
        for (usize i = 0; i < c.types.size(); ++i) {
            Type* t = c.types[i].get();
            if (i >= known_types || !t->module || from.contains(t->module)) selected.add(t);
        }
    }
    String types = c.emit_types(whole ? nullptr : &selected.seen, whole ? c.types.size() : known_types);
    if (!whole) used.scan(types);
    out += types;

    for (auto* r : c.functions) {
        if (whole) {
            out += c.prototype(r);
            continue;
        }
        if (local_prototype(r) || !used.contains(r->cpp)) continue;
        // External declarations have no body scope, so ownership always
        // comes from the declaring symbol.
        auto* m = r->sym ? r->sym->scope->module : nullptr;
        bool visible = !m || from.contains(m) || (r->owner ? selected.seen.contains(r->owner) : r->sym->scope == m->exports);
        if (visible) out += c.prototype(r);
    }
    for (auto* r : uses)
        if (!whole && local_prototype(r)) out += c.prototype(r);

    if (group)
        for (auto* m : c.order) {
            out += c.import_scope(m->exports, used);
            if (from.contains(m)) out += c.import_scope(m->impl, used);
        }
    return out;
}

// Most programs use a small part of each library unit. A whole program binds
// the rest of a unit's plain routines and methods only when something refers
// to them. Virtual methods belong to their class table.
bool Groups::on_demand(Routine* r) const {
    auto* m = module_of(r);
    return whole && m && m->builtin && !r->nested && !r->is_virtual && !r->class_init && !r->initializer_ref && !bound.contains(r);
}

const Groups::Root& Groups::root() {
    if (root_) return *root_;
    root_.emplace();
    {
        Scoped restore(c);
        c.inline_uses = &root_->calls;
        root_->metadata = c.emit_vtables(0, known_types);
    }
    for (auto* m : c.order) root_->storage += c.emit_scope(m->exports, true) + c.emit_scope(m->impl, true);
    return *root_;
}

Program::Group Groups::translate(usize group) {
    Body body;
    current = group;
    output = &body;
    // Each body has an independent scope and a known end. Resume there
    // after a diagnostic instead of guessing how to resynchronize tokens.
    for (auto* r : members[group]) {
        if (on_demand(r)) continue;
        if (quiet.erase(r)) {
            bound.erase(r);
            inlines.erase(r);
        }
        try { bind(r, body); }
        catch (const Error&) {}
    }
    String run = startup(group, body);
    String metadata;
    if (!group) {
        usize next = 0;
        do {
            if (!whole) break;
            // Binding appends the methods of each new specialization, and
            // the library routines that a body calls.
            while (known_functions < c.functions.size() || next < body.calls.size()) {
                bool added = known_functions < c.functions.size();
                auto* r = added ? c.functions[known_functions++] : body.calls[next++];
                if (added == on_demand(r)) continue;
                try { bind(r, body); }
                catch (const Error&) {}
            }
            known_types = c.types.size();
            c.number_classes();
            // Interface tables can name more of them.
            root_.reset();
            body.calls.insert(body.calls.end(), root().calls.begin(), root().calls.end());
        } while (std::any_of(body.calls.begin() + next, body.calls.end(), [&](Routine* r) { return on_demand(r); }));
        if (!whole) body.calls.insert(body.calls.end(), root().calls.begin(), root().calls.end());
        metadata = root().metadata;
    }
    // Copy inline bodies and late specializations until nothing new turns
    // up. A private out-of-line callee contributes its prototype alone.
    UnorderedSet<Routine*> seen;
    Vec<Routine*> uses, foreign;
    usize late = known_functions, tables = known_types;
    String late_tables; // of the late classes, which can be all that uses a method
    for (usize k = 0;;) {
        if (late == c.functions.size() && k == body.calls.size()) {
            if (whole || tables == c.types.size()) break;
            usize end = c.types.size();
            Scoped restore(c);
            c.inline_uses = &body.calls;
            late_tables += c.emit_vtables(tables, end);
            tables = end;
            continue;
        }
        if (late < c.functions.size()) {
            auto* r = c.functions[late++];
            r->late = true;
            try { bind(r, body); }
            catch (const Error&) {}
            continue;
        }
        auto* r = body.calls[k++];
        if (whole || !seen.insert(r).second) continue;
        auto* m = module_of(r);
        if (importable(r) && !r->late && m && m->group != group) {
            foreign.push_back(r);
            examine(r);
        }
        if (local_prototype(r) || r->share_body()) uses.push_back(r);
        auto it = inlines.find(r);
        if (!r->share_body() || it == inlines.end()) continue;
        body.text += it->second.text;
        body.calls.insert(body.calls.end(), it->second.calls.begin(), it->second.calls.end());
    }
    output = nullptr;
    if (diag_errors()) diag_finish();

    Program::Group result;
    auto from = sources(group, uses);
    UnorderedSet<Type*> tested;
    for (auto* m : c.order)
        if (from.contains(m))
            for (auto* t : m->class_tests)
                if (tested.insert(t).second) late_tables += c.class_test(t);
    String storage;
    if (!group) storage = root().storage;
    storage += c.emit_late_storage();
    if (!group) {
        c.emit_startup(body.text, run);
        metadata += c.emit_resources();
    }
    String infos = c.emit_type_infos({late_tables, metadata, storage, body.text});
    Mentions used;
    if (!whole)
        for (StringView text : {StringView(infos), StringView(late_tables), StringView(metadata), StringView(storage), StringView(body.text)})
            used.scan(text);
    String specialized = whole ? String() : instances(used);
    String types = declarations(group, uses, from, used) + infos + late_tables;
    String& out = result.source;
    StringView prelude = runtime();
    out.reserve(prelude.size() + types.size() + metadata.size() + storage.size() + body.text.size() + 65536);
    if (count() > 1) out += group ? "#define PS_IMPORT_RUNTIME 1\n" : "#define PS_IMPORT_RUNTIME 0\n";
    if (c.dynamic_classes) out += "#define PS_DYNAMIC_CLASSES 1\n";
    if (reads_heap_status()) out += "#define PS_TRACK_HEAP 1\n";
    out += prelude;
    if (c.units.contains("fpwritejpeg")) out += image_runtime();
    if (c.uses_variants()) out += variant_runtime();
    out += groups::literals(c.literals, {metadata, storage, body.text});
    out += types;
    out += metadata;
    out += storage;
    out += body.text;
    if (!whole) {
        result.imports = imported(foreign) + specialized;
    }
    check_unused_generics(group);
    if (c.options.verbose)
        std::fprintf(stderr, "Pascal: group %zu, %zu modules, %zu routines, %zu bytes\n", group, c.order.size(),
                     members[group].size(), out.size());
    return result;
}

// Keys. Token text determines meaning, positions only matter to debuggers.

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
        h.add_u64(at->word->hash ^ (mode_key + u64(at->kind) * 0x9e3779b97f4a7c15 + at->escaped));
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
        // The same header can mean something else on the other side of a
        // constant or a type, but not of another routine.
        for (const Range& range : headers) {
            Hash128 text = hash(range);
            unit.exported.push_back(Hasher().add_u64(text.lo).add_u64(text.hi).add_u64(unit.place(begin, range.begin)).finish());
        }
        unit.interface = hash({begin, middle}, std::move(headers));
        unit.implementation = hash({middle, end});
        // Bodies and private routine headers only matter to their own group
        // and to those that import from it, which record them separately.
        Vec<Range> bodies = m->routines;
        if (m->initialization) bodies.push_back(m->initialization);
        if (m->finalization) bodies.push_back(m->finalization);
        unit.declarations = hash({middle, end}, std::move(bodies));
        UnorderedSet<const Lexeme*> words;
        for (const Token& t : m->tokens)
            if (t.kind == TK::Id && words.insert(t.word->folded).second) unit.words.push_back(t.word->folded);
    });
    hash_contracts();
}

// The implementation can bind a routine to an external one, ask for inlining
// or start with a raise. Callers elsewhere are compiled for one of these, and
// their own headers say nothing about it.
void Groups::hash_contracts() {
    for (usize i = 0; i < known_functions; ++i) {
        const Routine* r = c.functions[i];
        if (r->implementation_only && !r->operation.empty()) units.at(r->sym->scope->module).operators.push_back(r);
        auto* m = r->sym && r->sym->scope ? r->sym->scope->module : nullptr; // an external one has no scope of its own
        if (!m || m->builtin || r->nested || r->specialization_depth) continue;
        bool diverges = never_returns(r);
        if (!r->external && !r->inline_hint && !r->no_inline && !diverges && r->convention == Convention::Default) continue;
        const Lexeme* name = !r->owner && r->at->kind == TK::Id ? r->at->word->folded : nullptr;
        Hash128& all = units.at(m).contracts[name];
        Hasher h;
        h.add_u64(all.lo).add_u64(all.hi).field(r->name).field(r->external ? r->cpp : String()).field(r->library);
        h.add_u64(r->external + 2 * r->inline_hint + 4 * r->no_inline + 8 * diverges).add_u64(u64(r->convention));
        all = h.finish();
    }
}

// The number of tokens before a routine that belong to other declarations.
usize Groups::Unit::place(At begin, At at) const {
    auto gap = std::partition_point(gaps.begin(), gaps.end(), [&](const Gap& g) { return g.at < at; });
    if (gap == gaps.end() || gap->at != at) return 0; // written elsewhere, inside a class
    return usize(at - begin) - gap->before;
}

// A copied body refers to declarations of its own unit. The headers of its
// routines, both private and exported, decide which overload it means and
// supply default arguments. Any with a matching name count, and so does
// whether the body comes after the declaration. Operators have no name, and
// neither does a helper that replaces a method, so the position counts too.
Hash128 Groups::hash(Routine* r) const {
    Hasher h;
    Hash128 text = hash(r->source);
    h.add_u64(text.lo).add_u64(text.hi).add_u64(r->initializer_ref);
    auto* m = module_of(r);
    auto add = [&](Hash128 x) { h.add_u64(x.lo).add_u64(x.hi); };
    if (m) {
        const auto& contracts = hashes(m).contracts;
        At begin = m->tokens.data();
        h.add_u64(hashes(m).place(begin, r->source.begin));
        auto declared = [&](const Routine* x) {
            add(hash(x->header));
            h.add_u64(x->sym->declared_at <= r->binding_limit).add_u64(hashes(m).place(begin, x->header.begin));
        };
        for (auto* x : hashes(m).operators) declared(x);
        if (auto it = contracts.find(nullptr); it != contracts.end()) add(it->second);
        for (At at = r->source.begin; at < r->source.end; ++at) {
            if (at->kind != TK::Id) continue;
            if (auto it = contracts.find(at->word->folded); it != contracts.end()) add(it->second);
            for (const Scope* scope : {m->impl, m->exports}) {
                auto it = scope->names.find(at->text());
                if (it == scope->names.end()) continue;
                for (auto* s = it->second; s; s = s->overload) {
                    if (s->routine && s->routine != r) declared(s->routine);
                    else h.add_u64(s->declared_at <= r->binding_limit);
                }
            }
        }
        for (usize i = 0; i < m->exported.size(); ++i)
            if (!m->exported[i].name) add(hashes(m).exported[i]);
    }
    return h.finish();
}

// The table's order depends on addresses, the sum does not.
template<class F> void Groups::add_contracts(Hasher& h, const Unit& unit, F&& relevant) {
    u64 lo = 0, hi = 0;
    for (const auto& [name, contract] : unit.contracts)
        if (!name || relevant(name)) lo += contract.lo, hi += contract.hi;
    h.add_u64(lo).add_u64(hi);
}

// The complete unit, as the bodies of its generics see it.
Hash128 Groups::own(Module* m) const {
    const Unit& unit = hashes(m);
    Hasher h;
    auto add = [&](Hash128 x) { h.add_u64(x.lo).add_u64(x.hi); };
    add(unit.interface);
    for (Hash128 x : unit.exported) add(x);
    add(unit.implementation);
    return h.finish();
}

// Every interface that a unit can see, directly or through types. The
// routines of another unit only matter to code that mentions their names.
// Operators have no name to look for.
Hash128 Groups::visible(Module* unit) {
    if (auto it = visible_.find(unit); it != visible_.end()) return it->second;
    Vec<Module*> found;
    UnorderedSet<Module*> seen;
    auto add = [&](Scope* scope) {
        for (auto* m : scope->uses)
            if (seen.insert(m).second) found.push_back(m);
    };
    add(unit->exports);
    add(unit->impl);
    for (usize i = 0; i < found.size(); ++i) add(found[i]->exports);
    ++query;
    for (auto* word : hashes(unit).words) word->mentioned = query;
    Hasher h;
    for (auto* m : found) {
        const auto& hashed = hashes(m);
        h.field(m->name).add_u64(hashed.interface.lo).add_u64(hashed.interface.hi);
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

// An object defines the late specializations it uses and refers to the known
// ones. A declaration elsewhere can turn one kind into the other.
String Groups::instances(const Mentions& used) const {
    OrderedMap<String, char> found;
    for (const auto& g : c.generics)
        for (const auto& instance : g->instances)
            if (!known_instances.contains(instance->names.prefix)) found.emplace(instance->names.prefix, 'L');
    // The prefix ends with a hash of the arguments, between underscores.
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
    UnorderedSet<Module*> copied, generic;
    for (auto* r : uses) {
        line('R', r->cpp, hash(r).hex() + " " + result(r));
        if (r->share_body()) copied.insert(module_of(r));
    }
    for (usize i = known_functions; i < c.functions.size(); ++i)
        if (auto* m = module_of(c.functions[i])) generic.insert(m);
    UnorderedSet<const Type*> tested;
    for (auto* m : c.order) {
        if (copied.contains(m)) line('D', m->name, hashes(m).declarations.hex() + visible(m).hex());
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
            // An edit can leave the imported part alone. Most often the
            // routine was and still is too large to copy at all.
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

// Methods of a specialization live with the generic declaration, but depend
// on type arguments that its unit might not import. What those mean follows
// from the declarations of the units that wrote them.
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
    h.add_u64(c.dynamic_classes).add_u64(reads_heap_status()).add_u64(c.units.contains("cwstring"))
     .add_u64(c.describes_classes()).add_u64(c.uses_variants());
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
        // Private constants and helpers leave the shared storage as it is.
        String types = c.emit_types(nullptr, known_types);
        h.field(types).field(root().metadata).field(root().storage);
        // Code of this group mentions its other callees by name.
        Mentions used;
        for (StringView text : {StringView(types), StringView(root().metadata), StringView(root().storage)}) used.scan(text);
        for (auto* m : c.order) {
            h.field(m->name).add_u64(bool(m->initialization) + 2 * bool(m->finalization) + 4 * generic_units.contains(m));
            for (auto* r : m->class_inits) h.field(r->cpp);
        }
        for (auto* r : c.functions)
            if (!local_prototype(r) && used.contains(r->cpp)) h.field(c.prototype(r));
        for (const auto& r : c.resources) h.field(r.type).field(r.name).add_u64(r.language).field(r.data);
    }
    h.field(imports);
    return h.finish().hex();
}

} // namespace Ftl::Pascal
