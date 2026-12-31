// MIT License, see LICENSE
#include "pascal/groups.h"
#include "support/diag.h"
#include "support/parallel.h"

namespace Ftl::Pascal {

// Prescan likely dependencies in parallel using tokens from uses clauses.
// Retry failures in load() with diagnostics enabled.
class Preload {
    Scanner& scanner;
    std::mutex lock;
    std::condition_variable changed;
    struct File { String path; StringView builtin; };
    Vec<File> queue;
    usize busy = 0;
    StringMap<Scanned> done;
    UnorderedSet<String> found;

    void follow(const File& file, const Scanned& unit) {
        auto* uses = scanner.words.identifier("uses");
        auto* in = scanner.words.identifier("in");
        auto& tokens = unit.tokens;
        for (usize i = 0; i < tokens.size(); ++i) {
            if (tokens[i].word->folded != uses || tokens[i].kind != TK::Id) continue;
            do {
                String name, path;
                for (++i; i < tokens.size() && (tokens[i].kind == TK::Id || tokens[i].text() == "."); ++i) {
                    if (tokens[i].word->folded == in) break;
                    name += tokens[i].text();
                }
                if (i + 1 < tokens.size() && tokens[i].word->folded == in) {
                    path = tokens[i + 1].text();
                    i += 2;
                }
                request(name, file.path, unit.unit_dirs, path);
            } while (i < tokens.size() && tokens[i].text() == ",");
        }
    }

    void request(const String& name, const String& from, const Vec<String>& dirs, const String& explicit_path) {
        {
            std::lock_guard<std::mutex> guard(lock);
            if (!found.insert(name).second) return;
        }
        File file{scanner.find_unit(name, from, dirs, explicit_path), {}};
        if (file.path.empty()) {
            StringView known = library_name(name);
            file.builtin = library_unit(known);
            if (file.builtin.empty()) return;
            file.path = "<" + String(known) + ">";
        }
        std::lock_guard<std::mutex> guard(lock);
        queue.push_back(std::move(file));
        changed.notify_one();
    }

    void work(usize stop_at) {
        std::unique_lock<std::mutex> guard(lock);
        for (;;) {
            changed.wait(guard, [&] { return !queue.empty() || !busy; });
            if (queue.empty() || queue.size() >= stop_at) return;
            File file = take_back(queue);
            ++busy;
            guard.unlock();
            Scanned unit;
            bool scanned = false;
            try {
                Quiet discard(true);
                unit = file.builtin.empty() ? scanner.scan(file.path) : scanner.scan_text(file.path, String(file.builtin), "delphi");
                follow(file, unit);
                scanned = true;
            } catch (const Error&) {}
            guard.lock();
            if (scanned) done.emplace(file.path, std::move(unit));
            if (!--busy && queue.empty()) changed.notify_all();
        }
    }

public:
    Preload(Scanner& s, const String& path) : scanner(s) {
        queue.push_back({path, {}});
        // Avoid thread startup for small programs.
        work(8);
        if (!queue.empty()) parallel_team(jobs(), 0, [&] { work(SIZE_MAX); });
    }

    bool take(const String& path, Scanned& unit) {
        auto it = done.find(path);
        if (it == done.end()) return false;
        unit = std::move(it->second);
        done.erase(it);
        return true;
    }
};

// Match the longest visible unit prefix. Remaining components may name nested types.
Scope* Parser::unit_qualifier(At first) {
    if (!is(".")) return nullptr;
    const String& id = first->text();
    if (id != "system" && !c.units.contains(id) && peek(2) != "." && !c.unit_paths.contains(id)) return nullptr;
    // Local declarations and members shadow a unit. Names imported from
    // other units, including a routine named after its unit, do not.
    if (auto* sym = scope->lookup(id, binding_limit))
        if (sym->scope->owner || sym->scope->module == scope->module) return nullptr;
    String name = id;
    Scope* unit = name == "system" ? &c.system : scope->unit(name);
    At after = pos + 1;
    for (At q = after; (!end || q < end) && q->kind == TK::Id; q += 2) {
        if ((end && q + 1 >= end) || q[1].kind != TK::Symbol || q[1].text() != ".") break;
        name += "." + q->text();
        if (auto* candidate = scope->unit(name)) {
            unit = candidate;
            after = q + 2;
        }
    }
    if (unit) pos = after;
    return unit;
}

void Parser::uses() {
    // An earlier unit can import a later one by name. Resolve every explicit
    // path relative to the file that supplied it before loading interfaces.
    Vec<Pair<At, String>> imports;
    Module& from = *scope->module;
    if (target_os_macos && pos->mode.objective_c && (from.program || scope == from.exports))
        imports.emplace_back(pos, "objc");
    if (take("uses")) {
        do {
            At at = ident();
            String name = at->text();
            while (take(".")) name += "." + ident()->text();
            if (take("in")) {
                if (pos->kind != TK::Text) fail("expected unit path after 'in'");
                At path = next();
                if (!c.unit_paths.contains(name) && !c.units.contains(name)) {
                    String file = c.scanner.find_unit(name, from.path, from.unit_dirs, path->text());
                    if (file.empty()) error(*at, "cannot find unit '" + name + "'");
                    c.unit_paths.emplace(name, std::move(file));
                }
            }
            imports.emplace_back(at, std::move(name));
        } while (take(","));
        expect(";");
    }

    for (auto& [at, name] : imports) {
        if (scope->unit(name) || name == "system")
            error(*at, "duplicate unit '" + name + "' in uses clause");
        Module* unit;
        auto it = c.units.find(name);
        if (it == c.units.end()) {
            auto path = c.unit_paths.find(name);
            String file = path != c.unit_paths.end() ? path->second : c.scanner.find_unit(name, from.path, from.unit_dirs);
            String declared;
            if (!file.empty()) {
                // FPC accepts a short import name for an explicitly named source file.
                // Keep the declared name for self-qualification and object identity.
                if (path != c.unit_paths.end()) {
                    StringView base = StringView(file).substr(file.rfind('/') + 1);
                    declared = fold(base.substr(0, base.rfind('.')));
                    it = c.units.find(declared);
                }
                unit = it != c.units.end() && it->second->path == file ? it->second : c.load(file);
            } else {
                name = library_name(name);
                String source(library_unit(name));
                if (source.empty()) error(*at, "cannot find unit '" + name + "'");
                it = c.units.find(name);
                unit = it != c.units.end() ? it->second : c.load("<" + name + ">", source);
            }
            if (unit->program || (unit->name != name && (name.size() > 8 || unit->name != declared)))
                error(*at, "expected unit '" + name + "' in " + unit->path);
        } else unit = it->second;
        if (unit->loading) error(*at, "circular unit interface dependency on '" + name + "'");
        scope->uses.push_back({unit, std::move(name)});
        from.dependencies.push_back(unit);
    }
}

// Keep symbol names stable across changes to the unit graph for incremental linking.
static String unit_prefix(const Module& m) {
    if (m.program) return "u0_";
    String prefix = "u_";
    for (u8 c : m.name) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) prefix += char(c);
        else {
            char code[8];
            std::snprintf(code, sizeof code, "_%02x", c);
            prefix += code;
        }
    }
    return prefix + "_";
}

// Register interfaces first because implementation dependencies can form cycles.
Module* Compiler::load(const String& path, const String& builtin) {
    if (options.verbose) std::fprintf(stderr, "Compiling %s\n", path.c_str());
    Module* m = new Module;
    Scoped restore(*this);
    active_module = m;
    modules.emplace_back(m);
    m->builtin = !builtin.empty();
    m->path = path;
    // Embedded RTL declarations use Delphi syntax and managed strings.
    // The user's -M switch must not change their types or layout.
    Scanned text;
    if (!preload || !preload->take(path, text))
        text = m->builtin ? scanner.scan_text(path, builtin, "delphi") : scanner.scan(path);
    m->tokens = std::move(text.tokens);
    m->conditionals = std::move(text.conditionals);
    m->unit_dirs = std::move(text.unit_dirs);
    for (auto& r : text.resources) resources.push_back(std::move(r));
    for (auto& lib : text.libraries) libraries.push_back(std::move(lib));
    bool root = m->builtin && path == "<system>";
    m->exports = root ? &system : scope(&system, m);
    if (root) system.module = m;
    m->impl = scope(m->exports);
    if (!m->conditionals.empty()) {
        Token last = m->tokens.back();
        m->undecided = std::make_unique<Undecided>();
        m->undecided->rest = std::move(m->tokens);
        m->undecided->symbols = std::move(text.symbols);
        m->tokens.assign(m->undecided->rest.size(), last);
    }
    Parser p(*this, m->exports, m->tokens.data(), &m->tokens.back());
    if (m->undecided) p.advance(nullptr);
    m->program = !p.take("unit");
    if (!m->program || p.take("program")) {
        At id = p.ident();
        m->name = id->text();
        m->title = id->spelling();
        while (p.take(".")) {
            m->name += "." + p.pos->text();
            m->title += "." + p.ident()->spelling();
        }
        if (m->program && p.take("(")) {
            do p.ident(); while (p.take(","));
            p.expect(")");
        }
        p.expect(";");
        if (!m->program && !root && !units.emplace(m->name, m).second)
            error(*id, "duplicate unit '" + m->name + "'");
    }
    load_variants(m);
    m->prefix = split_units ? unit_prefix(*m) : fresh("ps_unit");
    if (!m->program) {
        p.expect("interface");
        m->loading = true;
        p.uses();
        p.declarations(true);
        if (m->name == "objc")
            if (auto* id = m->exports->local("id"); id && id->role == Role::Type && id->type->kind == Kind::Pointer)
                b.objc_id = id->type;
        p.expect("implementation");
        m->loading = false;
    }
    m->implementation = p.pos;
    return m;
}

void Compiler::implementation(Module* m) {
    Scoped restore(*this);
    active_module = m;
    Parser p(*this, m->impl, m->implementation, &m->tokens.back());
    p.uses();
    p.declarations();
    if (p.is("begin")) {
        Range r = p.capture_body();
        m->initialization = {r.begin + 1, r.end - 1};
    } else if (!m->program) {
        auto section = [&]() -> Range {
            At start = p.pos;
            int depth = 0;
            while (!p.done()) {
                if (p.pos->kind == TK::Directive) {
                    p.decide(p.pos);
                    continue;
                }
                if (!depth && (p.is("end") || p.is("finalization"))) break;
                if (p.is("begin") || p.is("case") || p.is("try")) ++depth;
                if (p.is("end")) --depth;
                ++p.pos;
            }
            return {start, p.pos};
        };
        if (p.take("initialization")) m->initialization = section();
        if (p.take("finalization")) m->finalization = section();
        p.expect("end");
    } else p.fail("expected 'begin' for program body");
    p.expect(".");
    if (!p.done()) p.fail("unexpected input after end of program or unit");
}

void Compiler::visit(Module* m) {
    if (m->visited) return;
    m->visited = true;
    for (auto* dep : m->dependencies) visit(dep);
    m->place = order.size();
    order.push_back(m);
}

bool Compiler::follows(const Routine* r) const {
    const Module* m = r->sym->scope->module;
    if (!m || !active_module) return true;
    if (m != active_module) return m->place < active_module->place;
    return !current_body || r->body.begin < current_body;
}

// Wall time of each frontend phase, printed with -v.
struct Phases {
    bool on;
    std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
    explicit Phases(bool on) : on(on) {}
    void next(const char* name) {
        if (!on) return;
        auto now = std::chrono::steady_clock::now();
        std::fprintf(stderr, "Pascal: %-12s %7.1f ms\n", name,
                     std::chrono::duration<double, std::milli>(now - last).count());
        last = now;
    }
};

static void bind_program(Compiler& c, const String& path) {
    Phases phases(c.options.verbose);
    c.setup();
    c.preload = std::make_unique<Preload>(c.scanner, path);
    phases.next("scan");
    Module* root = c.load(path);
    for (usize i = 0; i < c.modules.size(); ++i) c.implementation(c.modules[i].get());
    c.visit(c.system.module);
    c.visit(root);
    c.preload.reset();
    phases.next("declarations");
    c.prepare_types();
    c.active_module = nullptr;
    phases.next("layouts");
}

Compiler::Compiler(const Options& o) : options(o), scanner(o) {
    if (std::ranges::contains(o.undefines, "fpc_use_pc24_math")) pc24_math = false;
    else if (std::ranges::contains(o.defines, "fpc_use_pc24_math")) pc24_math = true;
}
Compiler::~Compiler() = default;

Program::Program(const String& path, const Options& options, bool separate)
    : options_(options), compiler_(new Compiler(options_)) {
    // Each Pascal unit supplies its own source lines on demand.
    diag_set_source("", 0);
    diag_resolve_warning_groups(false);
    compiler_->split_units = separate;
    try {
        bind_program(*compiler_, path);
        groups_ = std::make_unique<Groups>(*compiler_, separate);
    } catch (const Error&) { diag_finish(); }
    // Finish before the driver forks native compilation workers.
    if (separate) diag_summary();
}

Program::~Program() = default;
const Vec<Library>& Program::libraries() const { return compiler_->libraries; }
usize Program::groups() const { return groups_->count(); }
usize Program::weight(usize group) const { return groups_->weight(group); }
String Program::key(usize group, const String& imports) { return groups_->key(group, imports); }

Program::Group Program::translate(usize group) {
    Phases phases(options_.verbose);
    Group result;
    try { result = groups_->translate(group); }
    catch (const Error&) { diag_finish(); }
    diag_summary();
    phases.next("bodies");
    return result;
}

bool Program::write(const Sink& sink, bool trees) {
    Phases phases(options_.verbose);
    try { groups_->write_program(sink, trees); }
    catch (const Error&) { return false; }
    phases.next("bodies");
    return !failed();
}

struct Stream::State {
    Program program;
    HeldReports held;
    std::mutex lock;
    std::condition_variable added;
    Vec<Unique<Piece>> pieces; // kept until parsing ends
    usize next = 0;
    bool done = false, cancelled = false, threaded = false;
    pthread_t binder{};

    void run() {
        HeldReports::active = &held;
        // Use plain C++ to check that tree lowering gives the same result.
        const bool trees = !std::getenv("FTLC_PASCAL_TEXT");
        program.write([&](Piece piece) {
            std::lock_guard<std::mutex> guard(lock);
            if (cancelled) throw Error{};
            pieces.push_back(std::make_unique<Piece>(std::move(piece)));
            added.notify_one();
        }, trees);
        HeldReports::active = nullptr;
        std::lock_guard<std::mutex> guard(lock);
        done = true;
        added.notify_one();
    }
};

Stream::Stream(const String& path, const Options& options, bool parallel)
    : state(new State{Program(path, options, false)}) {
    constexpr usize stack = usize{256} << 20;
    state->threaded = parallel && start_thread(state->binder, stack, [](void* arg) -> void* {
        set_stack_floor(stack);
        alternate_signal_stack();
        static_cast<State*>(arg)->run();
        return nullptr;
    }, state.get());
    if (!state->threaded) state->run();
}

const Vec<Library>& Stream::libraries() const { return state->program.libraries(); }

Stream::~Stream() {
    if (!state->threaded) return;
    {
        std::lock_guard<std::mutex> guard(state->lock);
        state->cancelled = true;
    }
    pthread_join(state->binder, nullptr);
}

bool Stream::next(StringView& text, Vec<const void*>& trees) {
    State& s = *state;
    {
        std::unique_lock<std::mutex> guard(s.lock);
        s.added.wait(guard, [&] { return s.next < s.pieces.size() || s.done; });
        if (s.next < s.pieces.size() && !(s.done && s.held.failed)) {
            const Piece& piece = *s.pieces[s.next++];
            guard.unlock();
            text = piece.text;
            // Later inlining still needs the nodes. Keep only one root list.
            if (piece.trees) {
                auto roots = std::move(piece.trees->list);
                trees.insert(trees.end(), roots.begin(), roots.end());
            }
            return true;
        }
    }
    s.held.print();
    if (diag_errors()) diag_finish();
    diag_summary();
    return false;
}

} // namespace Ftl::Pascal
