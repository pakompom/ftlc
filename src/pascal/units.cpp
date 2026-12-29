// MIT License, see LICENSE
#include "pascal/model.h"
#include "support/diag.h"

namespace Ftl::Pascal {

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
            String file = c.scanner.find_unit(name, scope->module->path, path);
            if (!file.empty()) unit = c.load(file);
            else {
                String source(path.empty() ? library_unit(name) : StringView());
                if (source.empty()) error(*at, "cannot find unit '" + name + "'");
                unit = c.load("<" + name + ">", source);
            }
            if (unit->name != name || unit->program) error(*at, "expected unit '" + name + "' in " + unit->path);
        } else unit = it->second;
        if (unit->loading) error(*at, "circular unit interface dependency on '" + name + "'");
        scope->uses.push_back(unit);
        scope->module->dependencies.push_back(unit);
    } while (take(","));
    expect(";");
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
    m->prefix = split_units ? "pu" + std::to_string(modules.size()) : fresh("ps_unit");
    // Embedded RTL declarations use Delphi syntax and managed strings.
    // The user's -M switch must not change their types or layout.
    m->tokens = m->builtin ? scanner.scan_text(path, builtin, "delphi") : scanner.scan(path);
    m->exports = scope(&system, m);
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
        if (!m->program && !units.emplace(m->name, m).second)
            error(*id, "duplicate unit '" + m->name + "'");
    }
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

Translation translate(const String& path, const Options& options, bool separate) try {
    // Each Pascal unit supplies its own source lines on demand.
    diag_set_source("", 0);
    diag_resolve_warning_groups(false);
    Compiler compiler(options);
    Phases phases(options.verbose);
    compiler.split_units = separate;
    compiler.setup();
    Module* root = compiler.load(path);
    phases.next("interfaces");
    for (usize i = 0; i < compiler.modules.size(); ++i)
        compiler.implementation(compiler.modules[i].get());
    compiler.visit(root);
    phases.next("declarations");
    compiler.prepare_types();
    for (auto& [s, token, limit, condition] : compiler.assertions) {
        compiler.active_module = s->module;
        // Keep token addresses valid as long as any symbols originating
        // here, even after the assertion has been checked.
        condition = compiler.scanner.scan_assertion(token);
        Parser parser(compiler, s, condition.data(), &condition.back());
        parser.binding_limit = limit;
        Expr value = parser.expression();
        if (!parser.done() || !value.constant) error(token, "expected a constant layout assertion");
        if (value.value) error(token, token.spelling());
    }
    compiler.active_module = nullptr;
    phases.next("layouts");
    Translation result = compiler.build(separate);
    phases.next("bodies");
    // Finish before the driver forks native compilation workers.
    diag_summary();
    return result;
} catch (const Error&) {
    diag_finish();
}

} // namespace Ftl::Pascal
