// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// The two objects share a completed parse. Names only need to be stable
// for the lifetime of that snapshot, so declaration order disambiguates
// private, overloaded and generated functions without another ABI.
#if defined(FTL_OS_MACOS) && defined(FTL_ARCH_A64)
#include <sys/mman.h>
namespace Ftl::Run { inline int exit_status(int ws); }
namespace Ftl::Edit {
constexpr usize capacity = 128u << 20;
struct Snapshot {
    usize base, original;
    // The two cold workers share this buffer. First writes a function
    // bitmap and call edges at the front, original code at the end. Once
    // the edges have been read, Base replaces the bitmap with its code.
    char data[capacity];
};
static Snapshot* saved;
static Clock::time_point began;
static String unit;
static bool active() { return phase == First || phase == Base || phase == Update; }

static void partition(Program& p) {
    bool hot = phase != Base;
    if (hot) {
        p.roots.clear();
        // The base owns the host ABI wrapper. It calls the replaceable
        // implementation through its ordinary internal symbol.
        for (auto& [_, names] : p.host_names) names[2] = 0;
    }
    p.native_object = true;
    UnorderedSet<Func*> selected;
    for (auto& b : bodies) selected.insert(b.f);
    for (usize k = 0; k < p.funcs.size(); ++k) {
        Func* f = p.funcs[k];
        if (f->link || !f->body) continue;
        bool owned = selected.contains(f);
        if (!hot && !owned && !saved->data[k]) continue;
        f->external = true;
        if (!f->c_runtime && interner().name(f->name) != target_start_hook && interner().name(f->name) != "__ftl_exit")
            f->link_name = interner().intern(".f" + std::to_string(k));
        if (owned == hot) p.roots.push_back(f);
        else f->imported = true;
    }
    // Keep the sole initializer and backing storage in the base object.
    for (usize k = 0; k < p.globals.size(); ++k) {
        Var* g = p.globals[k];
        g->id = i32(k);
        StringView n = interner().name(g->name);
        if (n != "environ" && n != "__ftl_envp" && n != "__ftl_tls_info" && n != "__ftl_tls_slot")
            g->link_name = interner().intern(".g" + std::to_string(k));
        g->external = true;
        if (hot) g->undefined = true, g->ro_image = false;
    }
}

// Lowering already visited every direct callee of the editable unit. Pass
// just that set back to the other fork, so the optimizer can still inline
// and discard private code everywhere else.
static void lowered(const Program& p, IR::Module& m) {
    // Lowering needs the source identity of main for its implicit return
    // of zero. Only the base emits a process entry stub that calls it.
    if (phase != Base) m.main = nullptr;
    if (phase == First) {
        saved->base = p.funcs.size();
        if (saved->base > capacity) fatal("too many functions for live editing");
        for (usize k = 0; k < p.funcs.size(); ++k) saved->data[k] = p.funcs[k]->lower_node != nullptr;
        UnorderedMap<StringView, u32> ids;
        for (u32 i = 0; i < bodies.size(); ++i) ids.emplace(interner().name(bodies[i].f->link_name), i);
        for (auto* f : m.funcs) {
            auto caller = ids.find(f->name);
            if (caller == ids.end()) continue;
            // The next build supplies stronger definitions for affected
            // functions. Unchanged bodies stay in the original object.
            f->weak_inline = true;
            for (auto* inst : IR::insts_of(*f)) {
                if (inst->op != IR::Op::Call || !inst->callee) continue;
                auto callee = ids.find(inst->callee->name);
                if (callee == ids.end()) continue;
                u32 edge[2] = {callee->second, caller->second};
                if (saved->base + sizeof(edge) > capacity) fatal("live call graph too large");
                std::memcpy(saved->data + saved->base, edge, sizeof(edge));
                saved->base += sizeof(edge);
            }
        }
    }
    for (auto* f : m.funcs)
        if (f->external) f->addressed = true;
    m.object_bytes = &unit;
}
static bool finish(const char* path) {
    if (phase == First) {
        if (unit.size() > capacity - saved->base) fatal("editable unit too large");
        saved->original = unit.size();
        std::memcpy(saved->data + capacity - unit.size(), unit.data(), unit.size());
        return true;
    }
    StringView original(saved->data + capacity - saved->original, saved->original);
    if (phase == Update) return Backend::NativeLink{}.write(path, {{saved->data, saved->base}, unit, original}, {}, true);
    if (unit.size() > capacity - saved->original) fatal("base unit too large");
    Backend::NativeLink{}.write(path, {unit, original});
    std::memcpy(saved->data, unit.data(), unit.size());
    saved->base = unit.size();
    return true;
}

// A single-threaded parser owns every arena. Each lowering pass is free to
// mutate its copy, start workers or report errors without a rollback log.
constexpr int closed = 76;
static Track::Recorder inputs;
static int wait_for(pid_t pid) {
    int ws = 0;
    while (waitpid(pid, &ws, 0) < 0)
        if (errno != EINTR) return 1;
    return Run::exit_status(ws);
}

static bool request(int status) {
    std::printf("ftlc: %d\n", status);
    std::fflush(stdout);
    char ch;
    for (;;) {
        ssize_t n = read(0, &ch, 1);
        if (n < 0 && errno == EINTR) continue;
        if (n != 1) return false;
        if (ch == '\n') return true;
    }
}

static void checkpoint(Program& program) {
    Track::recorder = nullptr;
    if (inputs.uncacheable) {
        phase = Off;
        serialize_frontend(false);
        return;
    }
    std::fprintf(stderr, "triac: %zu editable bodies\n", bodies.size());
    for (Phase step : {First, Base}) {
        pid_t pid = Run::fork_child();
        if (!pid) {
            serialize_frontend(false);
            phase = step;
            return;
        }
        if (int rc = wait_for(pid)) _exit(rc);
        if (step == First)
            for (usize at = program.funcs.size(); at < saved->base; at += 2 * sizeof(u32)) {
                u32 edge[2];
                std::memcpy(edge, saved->data + at, sizeof(edge));
                bodies[edge[0]].callers.push_back(edge[1]);
            }
    }
    // Both cold workers consumed the complete AST. From here on the
    // checkpoint only emits the small editable part. Prepare imports once
    // so a keystroke never dirties the pages holding every other function.
    phase = Update;
    partition(program);
    int status = 0;
    while (request(status)) {
        pid_t pid = Run::fork_child();
        if (!pid) {
            began = Clock::now();
            serialize_frontend(false);
            if (BuildCache::changed_inputs(inputs.entries, path).find_first_not_of('\0') != String::npos)
                refresh("dependency");
            updated = read_source(String(path).c_str());
            return;
        }
        status = wait_for(pid);
        if (status == stale) _exit(stale);
    }
    _exit(closed);
}

static int session(const Options& opt) {
    if (opt.inputs.size() != 1 || is_object_path(opt.inputs[0]) || input_lang(opt, opt.inputs[0]) >= Options::Lang::Asm
        || opt.compile_only || opt.syntax_only || opt.preprocess || opt.assembly || opt.emit_ir || opt.deps
        || !opt.facts.empty() || !opt.libs.empty() || opt.pgo != Options::Pgo::None || !opt.pgo_train.empty()
        || opt.fix != FixMode::Off || opt.link.debug || opt.plugin_trace || !opt.plugin_out.empty()
        || !diag_no_warnings() || !uncached_variable().empty())
        fatal("--live requires one -w C or C++ source without debug info, instrumentation or extra outputs");

    void* mem = mmap(nullptr, sizeof(Snapshot), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) fatal("cannot reserve live code cache");
    saved = static_cast<Snapshot*>(mem);
    // Keep a clean supervisor for dependency changes. A refresh consumes
    // the same request and responds only after the new executable is ready.
    for (;;) {
        pid_t pid = Run::fork_child();
        if (!pid) {
            serialize_frontend(true);
            path = opt.live;
            source = read_source(opt.live.c_str());
            Track::recorder = &inputs;
            phase = Record;
            ready = checkpoint;
            Options copy = opt;
            int status = compile_main(copy);
            std::fflush(nullptr);
            _exit(status);
        }
        int status = wait_for(pid);
        if (status == closed) return 0;
        if (status != stale && !request(status)) return status;
    }
}
}
#endif
