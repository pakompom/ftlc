// MIT License, see LICENSE
#include "pascal/groups.h"
#include "support/diag.h"

namespace Ftl::Pascal {

// Group units to amortize the cost of parsing shared declarations. Round
// unit sizes so small edits rarely change group assignments.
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
    constexpr usize min_groups = 4;
    usize count = min(units.size(), max(min_groups, (total + 511) / 512));
    Vec<usize> load(count);
    std::stable_sort(units.begin(), units.end(), [&](Module* a, Module* b) { return sizes[a] > sizes[b]; });
    for (auto* m : units) {
        auto* lightest = std::min_element(load.data(), load.data() + count);
        m->group = 1 + usize(lightest - load.data());
        *lightest += sizes[m];
    }
    // Once there is enough work for a full set of groups, let edits to the
    // program body reuse the runtime, class tables and global storage.
    if (count >= min_groups)
        for (auto* m : order)
            if (m->program) m->group = ++count;
    return count + 1;
}

bool mentions(StringView code, StringView name) {
    for (usize i = 0; (i = code.find(name, i)) != StringView::npos; ++i) {
        usize after = i + name.size();
        if ((!i || !cpp::name_char(code[i - 1])) && (after == code.size() || !cpp::name_char(code[after]))) return true;
    }
    return false;
}

void Mentions::scan(StringView text) {
    for (usize i = 0; i < text.size();) {
        if (!cpp::name_char(text[i])) {
            ++i;
            continue;
        }
        usize begin = i;
        while (i < text.size() && cpp::name_char(text[i])) ++i;
        if (text[begin] == 'u') names.insert(text.substr(begin, i - begin));
    }
}

Groups::Groups(Compiler& compiler, bool separate) : c(compiler), whole(!separate) {
    members.resize(separate ? assign_groups(c.order, c.functions) : 1);
    for (auto* r : c.functions) {
        auto* m = module_of(r);
        members[m ? m->group : 0].push_back(r);
    }
    known_types = c.types.size();
    known_functions = c.functions.size();
    known_generics = c.generics.size();
    for (const auto& g : c.generics) {
        generic_units.insert(g->module);
        for (const auto& instance : g->instances) known_instances.insert(instance->names.prefix);
    }
    c.groups = this;
    c.dynamic_classes = separate && !c.generics.empty();
    c.import_accessors = count() > 1 && c.options.import_accessors;
    // Separate objects must agree on class IDs before binding routine bodies.
    if (!separate) return;
    c.number_classes();
    hash_units(); // share the hashes across workers
}

// Enable per-allocation counters only if the program queries heap usage.
bool Groups::needs_value_ops() const {
    return c.units.contains("rttivalue") || c.scanner.words.has_identifier("finalizearray");
}

bool Groups::reads_heap_status() const { return c.scanner.words.has_identifier("getfpcheapstatus"); }

usize Groups::weight(usize group) const {
    usize n = 0;
    for (auto* m : c.order)
        if (m->group == group) n += m->tokens.size();
    return n;
}

bool Groups::local_prototype(const Routine* r) const {
    // Keep the prototype local to callers even if a body edit prevents inlining.
    return r->local_prototype() || (c.import_accessors && r->accessor_candidate());
}

bool Groups::importable(const Routine* r) const {
    return r->body && !r->no_inline && (r->inline_hint || (c.import_accessors && r->accessor_candidate()));
}

void Groups::append(Body& out, const Routine* r, const Body& routine) {
    if (routine.text.empty()) return;
    out.text += '\n';
    out.lines.line = 0;
    out.lines.move(out.text, r->at);
    out.text += routine.text;
    out.lines = routine.lines;
}

void Groups::bind(Routine* r, Body& out) {
    if (!bound.insert(r).second) return;
    Scoped restore(c);
    c.temporary = 0;
    c.active_module = module_of(r);
    c.method_depth = r->specialization_depth;
    c.current_body = r->body.begin;
    LocalNames names(c, r->cpp + "_b");
    NodeScope nodes;
    // Buffer the body until we know its cost.
    Body body;
    c.inline_uses = &body.calls;
    body.text = c.emit_routine(r, body.lines);
    if (!whole && r->share_body()) {
        inlines.emplace(r, std::move(body));
        out.calls.push_back(r);
        return;
    }
    append(out, r, body);
    out.calls.insert(out.calls.end(), body.calls.begin(), body.calls.end());
}

// The owning group must report errors even if a cache check already bound
// the routine silently. Resume at the next routine after a binding error.
void Groups::emit_body(Routine* r, Body& out) {
    if (quiet.erase(r)) {
        bound.erase(r);
        inlines.erase(r);
    }
    try { bind(r, out); }
    catch (const Error&) {}
}

void Groups::examine(Routine* r) {
    if (bound.contains(r)) return;
    quiet.insert(r);
    Quiet no_diagnostics;
    Body ignored;
    try { bind(r, ignored); }
    catch (const Error&) {}
}

// Run last so trial specializations don't affect code generation.
void Groups::check_unused_generics(usize group) {
    for (usize i = 0; i < known_generics; ++i) {
        Generic* g = c.generics[i].get();
        // Generics of the System unit have no module.
        if (!g->module || g->module->builtin || g->module->group != group || !g->instances.empty()) continue;
        usize first = c.functions.size();
        if (!c.try_generic(g)) continue;
        for (usize k = first; k < c.functions.size(); ++k) examine(c.functions[k]);
    }
    if (failed()) throw Error{};
}

void Groups::prepare(Routine* r) {
    // A call already rules out an accessor. Leave its callees for the
    // worker that will record their dependencies.
    if (!output || bound.contains(r)) return;
    auto* m = module_of(r);
    if (!m || m->group == current) bind(r, *output);
    else {
        analyzed.push_back(r);
        examine(r);
    }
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
        // Nested types and class variables can be used without appearing
        // in an instance field or method signature.
        if (t->members) include(t->members);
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

static String literals(const StringMap<String>& known, UnorderedSet<String>& defined, InitList<StringView> texts,
                       const Trees* trees = nullptr) {
    OrderedMap<StringView, const String*> used;
    auto use = [&](StringView name) {
        auto it = known.find(name);
        if (it != known.end() && defined.insert(it->first).second) used.emplace(it->first, &it->second);
    };
    if (trees)
        for (StringView name : trees->literals) use(name);
    for (StringView text : texts)
        for (usize i = 0; (i = text.find("LITERAL(ps_", i)) != StringView::npos;) {
            i += 8;
            use(text.substr(i, text.find(')', i) - i));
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
    NodeScope nodes;
    String body = p.statement_list();
    if (!p.done()) p.fail("unexpected input in unit or program body");
    String held;
    for (const auto& slot : main.held) held += slot.type + " " + slot.name + "{};\n";
    return "\nvoid " + name + "(){\n" + compiler.boxes(&main) + held + body + "}\n";
}

} // namespace groups

// Group zero also emits the calls that initialize and finalize all units in order.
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
            c.current_body = nullptr;
            out.lines = {};
            try { out.text += groups::unit_block(c, m, range, name); }
            catch (const Error&) {}
        };
        String finish;
        if (m->finalization) {
            finish = m->prefix + "_fini";
            block(m->finalization, finish);
        }
        // Finalize globals after the unit's finalization block and before its dependencies.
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

// Include private declarations for local units and imported bodies.
String Groups::declarations(usize group, const Vec<Routine*>& uses, const UnorderedSet<Module*>& from, Mentions& used) {
    String out = "\n#line 1 \"<Pascal declarations>\"\n";
    groups::Types selected;
    selected.include(&c.system);
    for (auto* m : c.order) selected.include(m->exports);
    for (auto* m : from)
        for (auto* t : m->type_uses) selected.add(t);
    for (usize i = 0; i < c.types.size(); ++i) {
        Type* t = c.types[i].get();
        if (i >= known_types || !t->module || from.contains(t->module)) selected.add(t);
    }
    Compiler::WrittenTypes written;
    String types = c.emit_types(&selected.seen, known_types, written);
    used.scan(types);
    out += types;

    for (auto* r : c.functions) {
        if (local_prototype(r) || !used.contains(r->cpp)) continue;
        // Use the declaring symbol because external routines have no body scope.
        auto* m = r->sym ? r->sym->scope->module : nullptr;
        bool visible = !m || from.contains(m) || (r->owner ? selected.seen.contains(r->owner) : r->sym->scope == m->exports);
        if (visible) out += c.prototype(r);
    }
    for (auto* r : uses)
        if (local_prototype(r)) out += c.prototype(r);

    if (group)
        for (auto* m : c.order) {
            out += c.import_scope(m->exports, used);
            if (from.contains(m)) out += c.import_scope(m->impl, used);
        }
    return out;
}

// Bind library routines on demand in whole-program builds. Class tables and
// generated record special members reference routines outside Pascal call sites.
bool Groups::on_demand(Routine* r) const {
    auto* m = module_of(r);
    return whole && m && m->builtin && !r->nested && !r->is_virtual && !r->class_init &&
           !r->lifetime && !r->initializer_ref && !bound.contains(r);
}

const Groups::Root& Groups::root() {
    if (root_) return *root_;
    root_.emplace();
    {
        Scoped restore(c);
        c.inline_uses = &root_->calls;
        NodeScope nodes;
        root_->metadata = c.emit_vtables(0, known_types);
    }
    root_->storage = c.emit_storage();
    return *root_;
}

// Track what the parser has already seen across pieces.
struct Groups::Pieces {
    Groups& g;
    Compiler& c;
    const Program::Sink& sink;
    Unique<Trees> trees;
    Compiler::WrittenTypes types;
    Compiler::UsedTypeInfos infos;
    UnorderedSet<const Routine*> prototypes;
    UnorderedSet<const Type*> tests;
    UnorderedSet<String> literals;
    usize functions = 0, calls = 0, variables = 0;

    // Emit only new declarations.
    String declarations(StringView text, const Vec<Routine*>& used) {
        String out = c.emit_types(nullptr, SIZE_MAX, types);
        auto declare = [&](Routine* r) {
            if (!r->nested && prototypes.insert(r).second) out += c.prototype(r);
        };
        for (; functions < c.functions.size(); ++functions)
            if (auto* r = c.functions[functions]; r->external || !g.on_demand(r)) declare(r);
        for (; calls < used.size(); ++calls) declare(used[calls]);
        for (auto* m : c.order)
            for (auto* t : m->class_tests)
                if (tests.insert(t).second) out += "inline bool " + t->tag + "_is(PsObject*);\n";
        String storage = c.emit_late_storage(variables);
        variables = c.late_variables.size();
        for (StringView part : {StringView(storage), text}) out += c.declare_type_infos(part, infos);
        return groups::literals(c.literals, literals, {storage, text}, trees.get()) + out + storage;
    }

    void write(Body& body) {
        String piece = declarations(body.text, body.calls);
        if (!piece.empty()) piece.insert(0, "\n#line 1 \"<Pascal declarations>\"\n");
        piece += body.text;
        body.text.clear();
        body.lines = {};
        send(std::move(piece));
    }

    void send(String text) {
        Piece piece{std::move(text), std::move(trees)};
        if (piece.trees) {
            Vec<StringView>().swap(piece.trees->literals);
            trees = std::make_unique<Trees>();
            trees->base = piece.trees->base + u32(piece.trees->list.size());
            c.trees = trees.get();
        }
        sink(std::move(piece));
    }
};

void Groups::write_program(const Program::Sink& sink, bool trees) {
    Body body;
    Pieces pieces{*this, c, sink, trees ? std::make_unique<Trees>() : nullptr};
    c.trees = pieces.trees.get();
    current = 0;
    output = &body;
    {
        String head, storage;
        if (reads_heap_status()) head += "#define PS_TRACK_HEAP 1\n";
        if (needs_value_ops()) head += "#define PS_TVALUE 1\n";
        head += runtime();
        if (c.uses_variants()) head += variant_runtime();
        storage = c.emit_storage();
        head += "static uint64_t ps_find_resource(const PsStr&,const PsStr&);\n"
                "static void* ps_resource_data(uint64_t,int64_t&);\n";
        head += "\n#line 1 \"<Pascal declarations>\"\n" + pieces.declarations(storage, {}) + storage;
        pieces.send(std::move(head));
    }
    auto add = [&](Routine* r) {
        emit_body(r, body);
        constexpr usize piece = 128 << 10;
        if (body.text.size() >= piece && !failed()) pieces.write(body);
    };
    for (auto* r : members[0]) if (!on_demand(r)) add(r);
    String run = startup(0, body), tables;
    for (usize next = 0;;) {
        // Binding can add specialized methods and calls to library routines.
        while (known_functions < c.functions.size() || next < body.calls.size()) {
            if (known_functions < c.functions.size()) {
                auto* r = c.functions[known_functions++];
                if (!on_demand(r)) add(r);
            } else {
                auto* r = body.calls[next++];
                if (on_demand(r)) add(r);
            }
        }
        // Interface tables can reference additional library routines.
        c.number_classes();
        Scoped restore(c);
        Vec<Routine*> methods;
        c.inline_uses = &methods;
        NodeScope nodes;
        tables = c.emit_vtables(0, c.types.size());
        body.calls.insert(body.calls.end(), methods.begin(), methods.end());
        if (std::none_of(body.calls.begin() + next, body.calls.end(), [&](Routine* r) { return on_demand(r); })) break;
    }
    output = nullptr;
    if (failed()) throw Error{};
    body.lines = {};
    UnorderedSet<const Type*> tests;
    for (auto* m : c.order)
        for (auto* t : m->class_tests)
            if (tests.insert(t).second) tables += c.class_test(t);
    body.text += "\n#line 1 \"<Pascal tables>\"\n" + tables + c.emit_late_class_inits() + c.emit_resources();
    c.emit_startup(body.text, run);
    String declarations = pieces.declarations(body.text, body.calls);
    declarations += c.define_type_infos(pieces.infos);
    check_unused_generics(0);
    pieces.send("\n#line 1 \"<Pascal declarations>\"\n" + declarations + body.text);
    c.trees = nullptr;
}

Program::Group Groups::translate(usize group) {
    Body body;
    current = group;
    output = &body;
    for (auto* r : members[group])
        if (!on_demand(r)) emit_body(r, body);
    String run = startup(group, body);
    String metadata;
    if (!group) {
        body.calls.insert(body.calls.end(), root().calls.begin(), root().calls.end());
        metadata = root().metadata;
    }
    // Follow transitive calls from inline bodies and late specializations.
    // Private out-of-line calls need only a prototype.
    UnorderedSet<Routine*> seen;
    Vec<Routine*> uses, foreign;
    usize late = known_functions, tables = known_types;
    String late_tables; // a vtable may be the only reference to a method
    for (usize k = 0;;) {
        if (late == c.functions.size() && k == body.calls.size()) {
            if (tables == c.types.size()) break;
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
        if (!seen.insert(r).second) continue;
        auto* m = module_of(r);
        if (importable(r) && !r->late && m && m->group != group) {
            foreign.push_back(r);
            examine(r);
        }
        if (local_prototype(r) || r->share_body()) uses.push_back(r);
        auto it = inlines.find(r);
        if (!r->share_body() || it == inlines.end()) continue;
        append(body, r, it->second);
        body.calls.insert(body.calls.end(), it->second.calls.begin(), it->second.calls.end());
    }
    // Calls inside an out-of-line function can still affect argument order.
    for (auto* r : analyzed)
        if (!r->late && seen.insert(r).second) foreign.push_back(r);
    output = nullptr;
    if (failed()) throw Error{};

    Program::Group result;
    auto from = sources(group, uses);
    UnorderedSet<Type*> tested;
    for (auto* m : c.order)
        if (from.contains(m))
            for (auto* t : m->class_tests)
                if (tested.insert(t).second) late_tables += c.class_test(t);
    String storage;
    if (!group) storage = root().storage;
    storage += c.emit_late_storage() + c.emit_late_class_inits();
    if (!group) {
        c.emit_startup(body.text, run);
        metadata += c.emit_resources();
    }
    Compiler::UsedTypeInfos described;
    String infos;
    for (const String* text : {&late_tables, &metadata, &storage, &body.text}) infos += c.declare_type_infos(*text, described);
    infos += c.define_type_infos(described);
    Mentions used;
    for (const String* text : {&infos, &late_tables, &metadata, &storage, &body.text}) used.scan(*text);
    String specialized = instances(used);
    String types = declarations(group, uses, from, used) + infos + late_tables;
    String& out = result.source;
    StringView prelude = runtime();
    out.reserve(prelude.size() + types.size() + metadata.size() + storage.size() + body.text.size() + 65536);
    if (count() > 1) out += group ? "#define PS_IMPORT_RUNTIME 1\n" : "#define PS_IMPORT_RUNTIME 0\n";
    if (c.dynamic_classes) out += "#define PS_DYNAMIC_CLASSES 1\n";
    if (reads_heap_status()) out += "#define PS_TRACK_HEAP 1\n";
    if (needs_value_ops()) out += "#define PS_TVALUE 1\n";
    out += prelude;
    if (c.uses_variants()) out += variant_runtime();
    UnorderedSet<String> literals;
    out += groups::literals(c.literals, literals, {metadata, storage, body.text});
    out += types;
    out += metadata;
    out += storage;
    out += body.text;
    result.imports = imported(foreign) + specialized;
    check_unused_generics(group);
    if (c.options.verbose)
        std::fprintf(stderr, "Pascal: group %zu, %zu modules, %zu routines, %zu bytes\n", group, c.order.size(),
                     members[group].size(), out.size());
    return result;
}

} // namespace Ftl::Pascal
