// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#if defined(FTL_OS_MACOS) && defined(FTL_ARCH_A64)
namespace Separate {
using namespace Ftl;

static void check(const Options& o) {
    if (!o.live.empty() || o.syntax_only || o.preprocess || o.assembly || o.emit_ir || o.link.debug
        || !o.facts.empty() || o.pgo != Options::Pgo::None || !o.pgo_train.empty()
        || o.fix != FixMode::Off || o.plugin_trace || !o.plugin_out.empty() || (o.deps && !o.compile_only))
        fatal("--separate takes source or object inputs without debug or instrumentation (use -c for dependencies)");
    for (const auto& [at, name] : o.libs)
        if (!runtime_library(name)) fatal("--separate: cannot link -l{}", name);
    for (usize k = 0; k < o.inputs.size(); ++k) {
        StringView path(o.inputs[k]);
        if (path == "-" || path.ends_with(".a") || (!is_object_path(path) && input_lang(o, path, k) >= Options::Lang::Asm))
            fatal("--separate: expected C or C++ source or a separate FTLC object, got '{}'", path);
    }
}

// A header may have thousands of users and failed search paths are shared
// just as heavily. Store each observation once and a bit set per object.
// A warm scan compares each path once and intersects those bits with the
// changed set. The front end still records its actual reads and probes.
using namespace BuildCache;
struct Dependencies {
    static constexpr StringView magic = "FTLC-D1\n";
    Vec<Track::Entry> inputs;
    UnorderedMap<String, usize> ids;
    UnorderedMap<String, String> uses;
    String changed;

    void load(const String& path, Hash128 flags) {
        String data;
        StringView body;
        if (!read_regular_file(path, data) || !unseal(data, magic, body)) return;
        Reader r{body};
        if (r.u() != flags.lo || r.u() != flags.hi) return;
        usize n = r.u();
        for (usize k = 0; r.ok && k < n; ++k) {
            auto kind = Track::Kind(r.u());
            inputs.push_back({kind, String(r.field()), String(r.field())});
        }
        while (r.ok && !r.in.empty()) {
            String file(r.field());
            uses.emplace(std::move(file), String(r.field()));
        }
        if (!r.ok) return inputs.clear(), uses.clear();
        changed = changed_inputs(inputs);
    }

    // A body edit usually reads the same headers. Reuse verified search
    // results and open the previous inputs in parallel. Only actual reads
    // enter the next graph, so adding or removing includes needs no replay.
    void prefetch(const String& path, Track::Recorder& rec) const {
        auto it = uses.find(path);
        if (it == uses.end()) return;
        const auto& mask = it->second;
        Vec<const Track::Entry*> reads;
        for (usize k = 0; k < inputs.size() && k / 8 < mask.size(); ++k) {
            if (!(mask[k / 8] & ~changed[k / 8] & (1 << (k % 8)))) continue;
            const auto& e = inputs[k];
            if (e.kind == Track::Identity) rec.identities.emplace(e.path, e.value);
            if (e.kind == Track::Read && e.path != path) reads.push_back(&e);
        }
        if (reads.size() < 8 || jobs() == 1) return; // Avoid worker startup for a few local includes.
        Vec<String> bytes(reads.size());
        parallel_for(iota_order(reads.size()), reads.size() * 15000, [&](u32 i) {
            if (!read_regular_file(reads[i]->path, bytes[i], O_NONBLOCK)) bytes[i].clear();
        });
        for (usize i = 0; i < reads.size(); ++i)
            if (!bytes[i].empty()) rec.headers[reads[i]->path] = {std::move(bytes[i]), reads[i]->value};
    }

    bool hit(const String& path) const {
        auto it = uses.find(path);
        if (it == uses.end() || it->second.empty() || it->second.size() > changed.size()) return false;
        for (usize j = 0; j < it->second.size(); ++j)
            if (it->second[j] & changed[j]) return false;
        return true;
    }

    void replace(const String& path, Vec<Track::Entry>& deps) {
        auto name = [](const Track::Entry& e) { return String(1, char(e.kind)) + e.path; };
        if (ids.empty())
            for (usize k = 0; k < inputs.size(); ++k) ids.emplace(name(inputs[k]), k);
        String& mask = uses[path];
        mask.clear();
        for (auto& e : deps) {
            auto [it, fresh] = ids.try_emplace(name(e), inputs.size());
            usize k = it->second;
            if (fresh) inputs.push_back(std::move(e));
            else inputs[k].value = std::move(e.value);
            if (mask.size() <= k / 8) mask.resize(k / 8 + 1);
            mask[k / 8] |= 1u << (k % 8);
        }
    }

    void save(const String& path, Hash128 flags, const Vec<String>& paths) {
        String out(magic);
        put_u64(out, flags.lo), put_u64(out, flags.hi), put_u64(out, inputs.size());
        for (auto& e : inputs)
            put_u64(out, e.kind), BuildCache::put_field(out, e.path), BuildCache::put_field(out, e.value);
        for (const auto& file : paths)
            if (auto it = uses.find(file); it != uses.end())
                BuildCache::put_field(out, file), BuildCache::put_field(out, it->second);
        seal(out);
        write_whole(path, out);
    }
};

// Common out-of-line runtime entry points pull in most of the allocator,
// formatted I/O and signal handling. Compile their closure once from the
// embedded C library. Inline fast paths stay in their callers, and ordinary
// linker reachability drops any unused part of the library.
static constexpr StringView runtime[] = {
    "__ftl_malloc_slow", "free", "realloc", "atexit", "abort", "__ftl_terminate_msg", "__ftl_out_of_memory",
    "__ftl_str_set_slow", "__ftl_str_copy_slow", "__ftl_str_append_slow", "__ftl_str_cat_slow", "__ftl_str_push_slow",
    "__ftl_vec_set_capacity_slow", "__ftl_vec_alloc_aligned", "__ftl_put_str", "__ftl_fflush_all", "__ftl_put_fmt_f64",
    "memcpy", "memset", "memmove"
};

// The normal -c format stores source for a whole-program build. Here the
// driver's graph ends at machine code. The linker never opens a source file.
// Each output owns one object per input, so old edits do not accumulate.
static int build(const Options& opt, int argc, char** argv, int cache_flag) {
    auto start = Clock::now();
    String dir = opt.output + ".ftlc";
    Vec<String> paths(opt.inputs.size());
    Vec<usize> dirty;
    Dependencies inputs;
    Hasher flags;
    String compiler = Track::stat_sig("/proc/self/exe", false);
    if (compiler.empty()) compiler = Track::stat_sig(argv[0], false);
    flags.field(current_dir()).field(compiler);
    if (const char* stamp = std::getenv("SOURCE_DATE_EPOCH")) flags.field(stamp);
    // parse_args retains the argv pointers. Do not let adding a translation
    // unit, reordering the link or changing -j invalidate every other object.
    UnorderedSet<const char*> files(opt.inputs.begin(), opt.inputs.end());
    for (int k = 1; k < argc; ++k) {
        StringView a(argv[k]);
        if (files.contains(argv[k]) || a.starts_with("--time") || a.starts_with("--cache")) continue;
        if (a == "-j") ++k;
        else if (!a.starts_with("-j")) flags.field(a);
    }
    // Avoid a library build for small programs. Explicit -c objects remain
    // self-contained and never require the cache directory at link time.
    bool shared = count_if(opt.inputs, [](const char* s) { return !is_object_path(s); }) >= 8;
    Hash128 key = flags.add_u64(shared).finish();
    bool reuse = !compiler.empty() && config(cache_flag == 0 ? 0 : 1).enabled && uncached_variable().empty();
    String index = dir + "/deps";
    if (reuse) inputs.load(index, key);
    for (usize k = 0; k < paths.size(); ++k) {
        const char* in = opt.inputs[k];
        if (is_object_path(in)) {
            paths[k] = in;
            continue;
        }
        String& p = paths[k];
        p = dir + "/" + Hasher().field(in).add_u64(u64(input_lang(opt, in, k))).finish().hex() + ".o";
        if (!inputs.hit(p)) dirty.push_back(k);
    }
    usize compiled = dirty.size();
    if (shared) {
        paths.push_back(dir + "/runtime.o");
        if (!inputs.hit(paths.back())) dirty.insert(dirty.begin(), opt.inputs.size());
    }
    auto scanned = Clock::now();
    if (!dirty.empty() && mkdir(dir.c_str(), 0777) && errno != EEXIST)
        fatal("cannot create '{}': {}", dir, std::strerror(errno));
    auto one = [&](usize k) {
        Options o = opt;
        Vec<Unit> lib;
        if (k == opt.inputs.size()) {
            parse_setup.runtime_exports = runtime;
            o.input = "<runtime>.c";
            o.predefs.clear(), o.include_dirs.clear(), o.quote_count = o.system_from = 0;
            o.input_langs = {Options::Lang::C};
            lib.emplace_back();
        } else {
            if (shared) parse_setup.runtime_imports = runtime;
            o.input = opt.inputs[k];
            o.input_langs = {opt.input_langs[k]};
        }
        o.inputs = {o.input};
        o.time_phases &= dirty.size() == 1, o.time_json = false;
        catch_crashes(o.inputs);
        Track::Recorder rec;
        if (reuse) Track::recorder = &rec;
        const String& p = paths[k];
        if (reuse && dirty.size() == 1) inputs.prefetch(p, rec);
        int rc = compile(o, lib.empty() ? nullptr : &lib, p.c_str());
        Track::recorder = nullptr;
        if (!rc && reuse) {
            // Publish after the atomic object rename. Tie the manifest to
            // that inode so a missing or replaced object forces a rebuild.
            if (rec.uncacheable) rec.entries.clear();
            else rec.entries.push_back({Track::Read, p, "@" + Track::stat_sig(p.c_str(), false)});
            if (dirty.size() == 1) inputs.replace(p, rec.entries);
            else {
                Vec<Candidate> out;
                out.push_back({std::move(rec.entries), key});
                write_whole(p + ".d", encode(out));
            }
        }
        return rc;
    };
    // Parsing and lowering use per-process arenas and a single interner.
    // Fan out only for a batch. Give the usual single edit every worker.
    if (dirty.size() == 1) {
        if (int rc = one(dirty[0])) return rc;
    } else if (!dirty.empty()) {
        usize cap = min(usize(jobs()), dirty.size()), running = 0, next = 0;
        int failed = 0;
        while (running || (!failed && next < dirty.size())) {
            while (!failed && running < cap && next < dirty.size()) {
                usize k = dirty[next++];
                if (!Run::fork_child()) {
                    set_jobs(jobs() / int(cap));
                    std::exit(one(k));
                }
                ++running;
            }
            int ws;
            while (waitpid(-1, &ws, 0) < 0)
                if (errno != EINTR) fatal("waiting for separate compiler: {}", std::strerror(errno));
            --running;
            failed = max(failed, Run::exit_status(ws));
        }
        if (failed) return failed;
        // Workers have independent arenas. Only batch builds need to pass
        // observations back to the parent. Fold them into the shared graph.
        if (reuse) for (usize k : dirty) {
            String file = paths[k] + ".d", bytes;
            Vec<Candidate> cs;
            if (read_regular_file(file, bytes) && decode(bytes, cs) && cs.size() == 1 && cs[0].result == key)
                inputs.replace(paths[k], cs[0].deps);
            else inputs.uses.erase(paths[k]);
            unlink(file.c_str());
        }
    }
    if (reuse && !dirty.empty()) inputs.save(index, key, paths);
    auto built = Clock::now();
    Vec<String> objects(paths.size());
    Vec<StringView> views(paths.size());
    parallel_for(iota_order(paths.size()), paths.size() * 100000, [&](u32 k) {
        if (!read_regular_file(paths[k], objects[k])) fatal("cannot read '{}'", paths[k]);
        views[k] = objects[k];
    });
    auto loaded = Clock::now();
    Backend::link_native(opt.output.c_str(), views);
    if (opt.time_phases || opt.time_json) {
        auto ms = [](auto a, auto b) { return std::chrono::duration<f64, std::milli>(b - a).count(); };
        auto end = Clock::now();
        if (opt.time_json)
            std::fprintf(stderr, "{\"compiled\":%zu,\"inputs\":%zu,\"scan\":%.6f,\"compile\":%.6f,"
                                 "\"load\":%.6f,\"link\":%.6f,\"total\":%.6f}\n",
                         compiled, opt.inputs.size(), ms(start, scanned) / 1000, ms(scanned, built) / 1000,
                         ms(built, loaded) / 1000, ms(loaded, end) / 1000, ms(start, end) / 1000);
        else
            std::fprintf(stderr, "ftlc: %zu/%zu compiled, scan %.2f ms, compile %.2f ms, load %.2f ms, link %.2f ms\n",
                         compiled, opt.inputs.size(), ms(start, scanned), ms(scanned, built), ms(built, loaded), ms(loaded, end));
    }
    return 0;
}
}
#endif
