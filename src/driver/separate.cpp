// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#if defined(FTL_NATIVE_LINK)
namespace Separate {
using namespace Ftl;

static void check(const Options& o) {
    if (!o.live.empty() || o.syntax_only || o.preprocess || o.assembly || o.emit_ir
        || !o.facts.empty() || o.pgo != Options::Pgo::None || !o.pgo_train.empty()
        || o.fix != FixMode::Off || o.plugin_trace || !o.plugin_out.empty() || (o.deps && !o.compile_only))
        fatal("--separate takes source or object inputs without instrumentation (use -c for dependencies)");
    for (usize k = 0; k < o.inputs.size(); ++k) {
        StringView path(o.inputs[k]);
        if (path == "-" || (!is_object_path(path) && input_lang(o, path, k) >= Options::Lang::Asm))
            fatal("--separate: expected Pascal, C or C++ source or a separate Triac object, got '{}'", path);
    }
}

// A header may have thousands of users and failed search paths are shared
// just as heavily. Store each observation once and a bit set per object.
// A warm scan compares each path once and intersects those bits with the
// changed set. The front end still records its actual reads and probes.
using namespace BuildCache;
struct PascalInputs {
    Vec<String> names;
    Vec<Pascal::Library> libraries;
};

struct Dependencies {
    static constexpr StringView magic = "FTLC-D2\n";
    Vec<Track::Entry> inputs;
    UnorderedMap<String, usize> ids;
    UnorderedMap<String, String> uses;
    String changed, linked;
    Atomic<bool> refreshed = false;

    void load(const String& path, Hash128 flags, const Vec<String>& paths, PascalInputs* pascal = nullptr) {
        String data;
        StringView body;
        if (!read_regular_file(path, data) || !unseal(data, magic, body)) return;
        BuildCache::Reader r{body};
        if (r.u() != flags.lo || r.u() != flags.hi) return;
        StringView output = r.field();
        usize n = r.u();
        for (usize k = 0; r.ok && k < n; ++k) {
            auto kind = Track::Kind(r.u());
            inputs.push_back({kind, String(r.field()), String(r.field())});
        }
        if (pascal) {
            for (usize left = r.u(); r.ok && left; --left) pascal->libraries.push_back({String(r.field()), bool(r.u())});
            for (usize left = r.u(); r.ok && left; --left) {
                pascal->names.emplace_back(r.field());
                uses.emplace(pascal->names.back(), String(r.field()));
            }
        }
        usize next = 0;
        while (r.ok && !r.in.empty()) {
            String file(r.field());
            if (next >= paths.size() || paths[next] != file) output = {};
            ++next;
            uses.emplace(std::move(file), String(r.field()));
        }
        if (!r.ok) return inputs.clear(), uses.clear();
        if (next == paths.size()) linked = output;
        changed = changed_inputs(inputs, {}, &refreshed);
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

    void save(const String& path, Hash128 flags, const Vec<String>& paths, StringView output,
              const PascalInputs* pascal) {
        String out(magic);
        put_u64(out, flags.lo), put_u64(out, flags.hi);
        BuildCache::put_field(out, output), put_u64(out, inputs.size());
        for (auto& e : inputs)
            put_u64(out, e.kind), BuildCache::put_field(out, e.path), BuildCache::put_field(out, e.value);
        auto store = [&](const String& file) {
            BuildCache::put_field(out, file);
            BuildCache::put_field(out, uses[file]);
        };
        // Keep the Pascal graph separate so native edits skip the Pascal frontend.
        if (pascal) {
            put_u64(out, pascal->libraries.size());
            for (const auto& lib : pascal->libraries) BuildCache::put_field(out, lib.name), put_u64(out, lib.framework);
            put_u64(out, pascal->names.size());
            for (const auto& file : pascal->names) store(file);
        }
        // Explicit objects have no source dependencies, but their names
        // and order are still part of the link.
        for (const auto& file : paths) store(file);
        seal(out);
        write_whole(path, out);
    }
};

// Common out-of-line runtime entry points pull in most of the allocator,
// formatted I/O and signal handling. Compile their closure once from the
// embedded C library. Inline fast paths stay in their callers, and ordinary
// linker reachability drops any unused part of the library.
static constexpr StringView runtime[] = {
    "__ftl_malloc_slow", "free", "realloc", "atexit", "__ftl_static_atexit", "abort", "__ftl_terminate_msg", "__ftl_out_of_memory",
    "__ftl_alloc", "__ftl_alloc_exc", "__ftl_node_take", "__ftl_node_alloc", "__ftl_node_free", "__ftl_vec_set_capacity",
    "__ftl_str_set_slow", "__ftl_str_copy_slow", "__ftl_str_append_slow", "__ftl_str_cat_slow", "__ftl_str_push_slow",
    "__ftl_vec_set_capacity_slow", "__ftl_alloc_aligned", "__ftl_put_str", "__ftl_fflush_all", "__ftl_put_fmt_f64",
    "memcpy", "memset", "memmove",
#if defined(FTL_OS_MACOS)
    "__ftl_tls_enter"
#endif
};

static Clock::time_point link(const Options& opt, Vec<String>& paths, Vec<String>& objects, Backend::NativeLink& linker) {
    usize added = 0;
    for (const auto& lib : opt.libs) {
        if (runtime_library(lib.name)) continue;
        String path = find_archive(opt, lib.name);
        if (path.empty()) fatal("--separate: cannot find -l{}", lib.name);
        paths.insert(paths.begin() + lib.at + added++, std::move(path));
    }
    objects.resize(paths.size());
    parallel_for(iota_order(paths.size()), paths.size() * 100000, [&](u32 k) {
        if (objects[k].empty() && !read_regular_file(paths[k], objects[k])) fatal("cannot read '{}'", paths[k]);
    });
    Vec<StringView> views, members;
    Vec<Unique<String>> owned;
    views.reserve(paths.size());
    for (usize k = 0; k < paths.size(); ++k) {
        StringView data = objects[k];
        if (!paths[k].ends_with(".a")) views.push_back(data);
        else archive_members(paths[k].c_str(), data, [&](StringView bytes, const String&) {
            // Regular members borrow the original file. Thin members are read separately.
            if (data.starts_with("!<thin>\n")) bytes = *owned.emplace_back(std::make_unique<String>(bytes));
            members.push_back(bytes);
        });
    }
    if (!members.empty()) Backend::select_native_members(views, members);
    auto loaded = Clock::now();
    linker.write(opt.output.c_str(), views, opt.native_options());
    return loaded;
}

static Hash128 command_key(const Options& opt, int argc, char** argv, bool shared = false, bool standalone = false) {
    Hasher flags;
    String compiler = Track::stat_sig(Ftl::self_exe(), false);
    if (compiler.empty()) compiler = Track::stat_sig(argv[0], false);
    if (compiler.empty() || !uncached_variable().empty()) return {};
    flags.field(current_dir()).field(compiler);
    if (opt.pascal_program) flags.field("pascal").field(opt.pascal_program);
    cache_inputs(flags, opt);
    // parse_args retains the argv pointers. Do not let adding a translation
    // unit, reordering the link or changing -j invalidate every other object.
    UnorderedSet<const char*> files(opt.inputs.begin(), opt.inputs.end());
    for (int k = 1; k < argc; ++k) {
        StringView a(argv[k]);
        if (files.contains(argv[k]) || a.starts_with("--time") || a.starts_with("--cache")) continue;
        if (a == "-j") ++k;
        else if (!a.starts_with("-j")) {
            flags.field(a);
            if (takes_value(a) && k + 1 < argc) flags.field(argv[++k]);
        }
    }
    return flags.add_u64(shared).add_u64(standalone).finish();
}

// Multi-megabyte sources can leave thousands of functions unchanged after
// inlining. Share one pack per source across edits, including explicit -c.
static int compile_unit(Options& o, Vec<Unit>* units, const char* object, const Config& cfg, Hash128 key,
                        FunctionPack& pack, bool quiet) {
    struct stat st;
    // The main Pascal file size excludes imported units.
    if (cfg.enabled && key != Hash128{} && o.opt_level >= 2 && !o.link.debug
        && (o.pascal_program || (!stat(o.input, &st) && st.st_size >= (4 << 20)))) {
        Hasher object_key;
        object_key.field("ftlc separate pack 1").field(current_dir()).field(o.input);
        if (o.pascal_program && object) object_key.field(object);
        Hash128 file = object_key.add_u64(u64(input_lang(o, o.input))).finish();
        pack.load(cfg, file, key.hex());
    }
    int rc = compile(o, units, object);
    pack.finish(!rc && (!Track::recorder || !Track::recorder->uncacheable), quiet);
    return rc;
}

// Track the Pascal unit graph once and native dependencies per object.
// Use translation keys as object names so cache hits skip body binding.
struct PascalBuild : PascalInputs {
    Pascal::Program* program = nullptr; // retained until process exit
    f64 seconds = 0;

    static String imports_path(const String& dir, usize k) { return dir + "/pascal" + std::to_string(k) + ".imports"; }

    void prepare(const Options& opt, Dependencies& deps, bool reuse, const String& dir) {
        if (names.size() >= 2 && names.back() == opt.pascal_program &&
            std::ranges::all_of(names, [&](const String& name) { return deps.hit(name); })) return;

        auto start = Clock::now();
        Track::Recorder rec;
        if (reuse) Track::recorder = &rec;
        auto options = opt.pascal;
        options.import_accessors = opt.opt_level >= 2;
        options.source_lines = opt.link.debug;
        program = new Pascal::Program(opt.pascal_program, options, true);
        if (libraries != program->libraries()) deps.linked.clear();
        libraries = program->libraries();
        Track::recorder = nullptr;
        if (rec.uncacheable) rec.entries.clear();
        if (reuse) deps.replace(opt.pascal_program, rec.entries);

        Vec<String> next(program->groups() + 1);
        for (usize i = 0; i < program->groups(); ++i) name(next, dir, i, reuse);
        next.back() = opt.pascal_program;
        if (names != next) deps.linked.clear();
        names = std::move(next);
        seconds = std::chrono::duration<f64>(Clock::now() - start).count();
    }

    // Compute the final object name once the worker records its imports.
    void name(Vec<String>& out, const String& dir, usize k, bool reuse) {
        String imports, key;
        if (reuse && read_regular_file(imports_path(dir, k), imports)) key = program->key(k, imports);
        out[k] = (key.empty() ? "stale:" : "part:") + std::to_string(k) + ":" + key;
    }

    String translate(const String& dir, usize k) {
        auto group = program->translate(k);
        write_whole(imports_path(dir, k), group.imports);
        return std::move(group.source);
    }
};

// The normal -c format stores source for a whole-program build. Here the
// driver's graph ends at machine code. The linker never opens a source file.
// Each output owns one object per input, so old edits do not accumulate.
static int build(Options& opt, int argc, char** argv, int cache_flag) {
    auto start = Clock::now();
    String dir = opt.output + ".ftlc";
    Vec<String> paths;
    paths.reserve(opt.inputs.size() + 1);
    Vec<usize> dirty;
    Dependencies inputs;
    // Avoid a library build for small programs. Explicit -c objects remain
    // self-contained and never require the cache directory at link time.
    usize sources = count_if(opt.inputs, [](const char* s) { return !is_object_path(s); });
    // A dylib has no main unit. Its initializer belongs to the single
    // runtime object even for links consisting only of prebuilt inputs.
    bool shared = sources >= 8 || opt.dylib;
    // Explicit objects have a stable position just like cached sources.
    // Archives need member selection and thin members can change separately.
    bool fixed_inputs = std::ranges::all_of(opt.libs, [](const auto& lib) { return runtime_library(lib.name); })
        && none_of(opt.inputs, [](StringView path) { return path.ends_with(".a"); });
    // A single closed unit can use ordinary whole-program optimization.
    // Plugin emitters can produce additional outputs outside this index.
    bool standalone = !opt.pascal_program && !opt.dylib && !opt.link.blocks && fixed_inputs && sources == 1 && opt.inputs.size() == 1 && opt.dylibs.empty()
        && opt.rpaths.empty() && Plugin::all().empty();
    Config cfg = config(cache_flag == 0 ? 0 : 1);
    // Explicit object links do not consume or update the source graph.
    Hash128 key = cfg.enabled && sources ? command_key(opt, argc, argv, shared, standalone) : Hash128{};
    bool reuse = key != Hash128{};
    bool owned_link = reuse && fixed_inputs;
    String index = dir + "/deps";
    String external;
    PascalBuild pascal;
    usize count = opt.inputs.size(), first = count, groups = 0;
    for (usize k = 0; k < count; ++k) {
        const char* in = opt.inputs[k];
        if (in == opt.pascal_program) {
            first = k;
            continue;
        }
        if (is_object_path(in)) {
            paths.push_back(in);
            if (owned_link) external += "/" + Track::stat_sig(in, false);
            continue;
        }
        // -x applies only to following inputs. The language belongs to
        // this source's key even if a closed build never writes the .o.
        auto id = Hasher().field(in).add_u64(u64(input_lang(opt, in, k))).finish();
        paths.push_back(dir + "/" + id.hex() + ".o");
    }
    if (shared) paths.push_back(dir + "/runtime.o");
    Vec<String> native;
    if (reuse) inputs.load(index, key, paths, opt.pascal_program ? &pascal : nullptr);
    if (opt.pascal_program) {
        pascal.prepare(opt, inputs, reuse, dir);
        pascal_libraries(opt, pascal.libraries);
        // Expand the program at its command-line position, retaining native link order.
        groups = pascal.names.size() - 1;
        count += groups - 1;
        for (auto& lib : opt.libs)
            if (lib.at > first) lib.at += groups - 1;
        if (owned_link) external += "/" + std::to_string(first);
        if (reuse) native = paths;
        paths.insert(paths.begin() + first, groups, String{});
        for (usize i = 0; i < groups; ++i) paths[first + i] = dir + "/pascal" + std::to_string(i) + ".o";
    }
    auto is_group = [&](usize k) { return k >= first && k < first + groups; };
    auto input = [&](usize k) { return k <= first ? k : k - groups + 1; };
    auto name = [&](usize k) -> const String& { return is_group(k) ? pascal.names[k - first] : paths[k]; };
    // Record external inputs outside the per-source dependency graph.
    // Replacing an object or library only invalidates the final link.
    auto link_stamp = [&] {
        String id = Track::stat_sig(opt.output.c_str(), false);
        id += external;
        for (const auto& lib : opt.dylibs) id += "/" + Track::stat_sig(lib.path.c_str(), false);
        return id;
    };
    bool linked = owned_link && !inputs.linked.empty() && inputs.linked == link_stamp();
    for (usize k = 0; k < count; ++k)
        if ((is_group(k) || !is_object_path(opt.inputs[input(k)])) &&
            (!inputs.hit(name(k)) || (standalone && !linked))) dirty.push_back(k);
    usize compiled = dirty.size();
    if (shared && !inputs.hit(paths.back())) dirty.insert(dirty.begin(), count);
    bool current = linked && dirty.empty();
    auto scanned = Clock::now();
    if (!dirty.empty() && (!standalone || reuse) && mkdir(dir.c_str(), 0777) && errno != EEXIST)
        fatal("cannot create '{}': {}", dir, std::strerror(errno));
    usize reused = 0, generated = 0;
    auto one = [&](usize k) {
        Options o = opt;
        Vec<Unit> lib;
        if (!is_group(k)) o.pascal_program = nullptr;
        if (o.pascal_program) {
            lib.emplace_back().src = pascal.translate(dir, k - first);
            o.input = o.pascal_program;
            o.pascal_unit();
            o.input_langs = {Options::Lang::Cxx};
        } else if (k == count) {
            parse_setup.runtime_exports = runtime;
            o.input = "<runtime>.c";
            o.predefs.clear(), o.include_dirs.clear(), o.quote_count = o.system_from = 0;
            o.input_langs = {Options::Lang::C};
            lib.emplace_back();
        } else {
            if (shared) parse_setup.runtime_imports = runtime;
            o.input = opt.inputs[input(k)];
            o.input_langs = {opt.input_langs[input(k)]};
        }
        o.inputs = {o.input};
        o.time_phases &= dirty.size() == 1, o.time_json = false;
        catch_crashes(o.inputs);
        FunctionPack pack;
        Track::Recorder rec;
        if (reuse) Track::recorder = &rec;
        const String& p = paths[k];
        if (reuse && dirty.size() == 1) inputs.prefetch(name(k), rec);
        int rc = compile_unit(o, lib.empty() ? nullptr : &lib, standalone ? nullptr : p.c_str(), cfg,
                              k != count ? key : Hash128{}, pack, opt.time_json || opt.time_phases);
        Track::recorder = nullptr;
        if (dirty.size() == 1) reused = pack.funcs.hits.load(), generated = pack.funcs.misses.load();
        // Generated code reuses the input path. The group key already tracks
        // Pascal source changes.
        if (is_group(k)) erase_if(rec.entries, [&](const auto& e) { return e.path == opt.pascal_program; });
        if (!rc && reuse) {
            // Publish after the atomic object rename. Tie the manifest to
            // that inode so a missing or replaced object forces a rebuild.
            if (rec.uncacheable) rec.entries.clear();
            else if (!standalone) rec.entries.push_back({Track::Read, p, "@" + Track::stat_sig(p.c_str(), false)});
            if (dirty.size() == 1) {
                if (is_group(k)) pascal.name(pascal.names, dir, k - first, reuse);
                inputs.replace(name(k), rec.entries);
            }
            else {
                Vec<Candidate> out;
                out.push_back({std::move(rec.entries), key});
                write_whole(p + ".d", encode(out, key));
            }
        }
        return rc;
    };
    // Parsing and lowering use per-process arenas and a single interner.
    // Fan out only for a batch. Give the usual single edit every worker.
    Backend::NativeLink linker;
    Vec<String> objects(paths.size());
    if (dirty.size() == 1) {
        // A large C++ build can have more saved code than input text.
        // Bind public names while the dirty input parses. Fixed positions
        // preserve weak symbol precedence even if the first input is dirty.
        std::thread reader;
        if (owned_link && (shared || (opt.pascal_program && count > 1)) && jobs() > 1)
            reader = std::thread([&] {
                for (usize i = 0; i < paths.size(); ++i)
                    if (i != dirty[0] && !read_regular_file(paths[i], objects[i])) objects[i].clear();
                linker.prepare(objects);
            });
        int rc = one(dirty[0]);
        if (reader.joinable()) reader.join();
        if (rc) return rc;
    } else if (!dirty.empty()) {
        usize cap = min(usize(jobs()), dirty.size()), running = 0, next = 0;
        // A large amalgamation can dwarf its callers. Only redistribute spare
        // workers for a clear outlier, since a small source may include a lot.
        usize heavy = 0, largest = 0, total = 0;
        if (cap < usize(jobs()))
            for (usize k : dirty) {
                struct stat st;
                usize bytes = is_group(k) ? pascal.program->weight(k - first) * 8 :
                    k < count && !stat(opt.inputs[input(k)], &st) ? usize(st.st_size) : 0;
                total += max(bytes, usize{65536});
                if (bytes > largest) largest = bytes, heavy = k;
            }
        bool dominant = largest > 4 * (total - largest);
        int failed = 0;
        while (running || (!failed && next < dirty.size())) {
            while (!failed && running < cap && next < dirty.size()) {
                usize k = dirty[next++];
                if (!Run::fork_child()) {
                    int workers = jobs() / int(cap);
                    if (dominant) workers = k == heavy ? jobs() - int(cap) + 1 : 1;
                    set_jobs(workers);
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
            if (is_group(k)) pascal.name(pascal.names, dir, k - first, reuse);
            if (read_regular_file(file, bytes) && decode(bytes, cs, key) && cs.size() == 1 && cs[0].result == key)
                inputs.replace(name(k), cs[0].deps);
            else inputs.uses.erase(name(k));
            unlink(file.c_str());
        }
    }
    auto built = Clock::now();
    auto loaded = built;
    if (!current && !standalone) loaded = link(opt, paths, objects, linker);
    if (reuse && (pascal.program || !dirty.empty() || (owned_link && (!linked || inputs.refreshed))))
        inputs.save(index, key, opt.pascal_program ? native : paths, owned_link ? link_stamp() : String{},
                    opt.pascal_program ? &pascal : nullptr);
    if (opt.time_phases || opt.time_json) {
        auto ms = [](auto a, auto b) { return std::chrono::duration<f64, std::milli>(b - a).count(); };
        auto end = Clock::now();
        if (opt.time_json) {
            std::fprintf(stderr, "{\"compiled\":%zu,\"inputs\":%zu,\"scan\":%.6f,\"compile\":%.6f,"
                                 "\"load\":%.6f,\"link\":%.6f,\"total\":%.6f",
                         compiled, count, ms(start, scanned) / 1000 - pascal.seconds, ms(scanned, built) / 1000,
                         ms(built, loaded) / 1000, ms(loaded, end) / 1000, ms(start, end) / 1000);
            if (opt.pascal_program) std::fprintf(stderr, ",\"pascal\":%.6f", pascal.seconds);
            FunctionPack::report(true, reused, generated);
            std::fputs("}\n", stderr);
        } else {
            if (opt.pascal_program) std::fprintf(stderr, "Pascal frontend %.2f ms\n", pascal.seconds * 1000);
            std::fprintf(stderr, "triac: %zu/%zu compiled, scan %.2f ms, compile %.2f ms, load %.2f ms, link %.2f ms\n",
                         compiled, count, ms(start, scanned) - pascal.seconds * 1000, ms(scanned, built), ms(built, loaded), ms(loaded, end));
            FunctionPack::report(false, reused, generated);
        }
    }
    return 0;
}
}
#endif
