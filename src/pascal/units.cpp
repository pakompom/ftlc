// MIT License, see LICENSE
#include "pascal/groups.h"
#include "support/diag.h"
#include "support/parallel.h"

namespace Ftl::Pascal {

// Scans the units of a program on several threads before they are needed.
// This follows `uses` clauses by their tokens and only guesses. A unit that
// cannot be scanned silently is left for load() to scan and report.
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
        // Most programs only have a few units, not worth waking threads for.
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

// A dotted prefix can be a namespace, a unit, or a unit followed by
// record/class names. Consume the longest visible unit name only.
Scope* Parser::unit_qualifier(At first) {
    if (!is(".")) return nullptr;
    String name = first->text();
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
    if (!take("uses")) return;
    do {
        At at = ident();
        String name = at->text();
        while (take(".")) name += "." + ident()->text();
        String path;
        if (take("in")) {
            if (pos->kind != TK::Text) fail("expected unit path after 'in'");
            path = next()->text();
        }
        if (scope->unit(name) || name == "system")
            error(*at, "duplicate unit '" + name + "' in uses clause");
        Module* unit;
        auto it = c.units.find(name);
        if (it == c.units.end()) {
            String file = c.scanner.find_unit(name, scope->module->path, scope->module->unit_dirs, path);
            if (!file.empty()) unit = c.load(file);
            else {
                name = library_name(name);
                String source(path.empty() ? library_unit(name) : StringView());
                if (source.empty()) error(*at, "cannot find unit '" + name + "'");
                it = c.units.find(name);
                unit = it != c.units.end() ? it->second : c.load("<" + name + ">", source);
            }
            if (unit->name != name || unit->program) error(*at, "expected unit '" + name + "' in " + unit->path);
        } else unit = it->second;
        if (unit->loading) error(*at, "circular unit interface dependency on '" + name + "'");
        scope->uses.push_back(unit);
        scope->module->dependencies.push_back(unit);
    } while (take(","));
    expect(";");
}

// Generated names must not depend on which other units a program has, or
// objects compiled earlier could no longer be linked.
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

// Register each interface before visiting implementations. The latter may
// have cycles, including an implementation importing its own dependents.
Module* Compiler::load(const String& path, const String& builtin) {
    if (options.verbose) std::fprintf(stderr, "Compiling %s\n", path.c_str());
    Module* m = new Module;
    Module* previous_module = active_module;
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
    m->assertions = std::move(text.assertions);
    m->unit_dirs = std::move(text.unit_dirs);
    for (auto& r : text.resources) resources.push_back(std::move(r));
    bool root = m->builtin && path == "<system>";
    m->exports = root ? &system : scope(&system, m);
    if (root) system.module = m;
    m->impl = scope(m->exports);
    Parser p(*this, m->exports, m->tokens.data(), &m->tokens.back());
    m->program = !p.take("unit");
    if (!m->program || p.take("program")) {
        At id = p.ident();
        m->name = id->text();
        while (p.take(".")) m->name += "." + p.ident()->text();
        if (m->program && p.take("(")) {
            do p.ident(); while (p.take(","));
            p.expect(")");
        }
        p.expect(";");
        if (!m->program && !root && !units.emplace(m->name, m).second)
            error(*id, "duplicate unit '" + m->name + "'");
    }
    m->prefix = split_units ? unit_prefix(*m) : fresh("ps_unit");
    if (!m->program) {
        p.expect("interface");
        m->loading = true;
        p.uses();
        p.declarations(true);
        // These RTL routines are implemented by the compiler and exported
        // from SysUtils as well as System.
        if (m->builtin && m->name == "sysutils") {
            for (const char* name : {"comparemem", "strcomp"})
                if (!m->exports->local(name)) define(m->exports, nullptr, Role::Intrinsic, b.nothing, name);
        }
        if (m->builtin && m->name == "strings") {
            for (const char* name : {"strlen", "strcomp", "strpas"})
                define(m->exports, nullptr, Role::Intrinsic, b.nothing, name);
        }
        p.expect("implementation");
        m->loading = false;
    }
    m->implementation = p.pos;
    active_module = previous_module;
    return m;
}

void Compiler::implementation(Module* m) {
    Module* previous_module = active_module;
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
    active_module = previous_module;
}

void Compiler::visit(Module* m) {
    if (m->visited) return;
    m->visited = true;
    for (auto* dep : m->dependencies) visit(dep);
    order.push_back(m);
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
    for (auto& [s, token, limit, condition] : c.assertions) {
        c.active_module = s->module;
        // Keep token addresses valid as long as any symbols originating
        // here, even after the assertion has been checked.
        condition = static_cast<const LayoutAssertion*>(token.word)->condition;
        Parser parser(c, s, condition.data(), &condition.back());
        parser.binding_limit = limit;
        Expr value = parser.expression();
        if (!parser.done() || !value.constant) error(token, "expected a constant layout assertion");
        if (value.value) error(token, token.spelling());
    }
    c.active_module = nullptr;
    phases.next("layouts");
}

Compiler::Compiler(const Options& o) : options(o), scanner(o) {}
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

} // namespace Ftl::Pascal
