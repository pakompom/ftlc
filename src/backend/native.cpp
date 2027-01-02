// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// Private, compiler-versioned object format for separate compilation. The
// cache boundary is exactly LinkImage: local branches are already fixed,
// calls and addresses are still symbolic. Keep each body's relocations
// together so an unused definition never pulls in its dependencies.
#include "backend/backend.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Ftl::Backend::Native {
struct Node;
using Definitions = UnorderedMap<StringView, Node*>;

// Each library owns the mapping backing its symbol and install-name
// views until the executable has been written.
struct LibraryFile {
    StringView bytes;
    explicit LibraryFile(const String& path) {
        int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        struct stat st{};
        if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || !st.st_size)
            fatal("cannot read dynamic library '{}'", path);
        void* p = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (p == MAP_FAILED) fatal("cannot map dynamic library '{}'", path);
        bytes = StringView(static_cast<const char*>(p), st.st_size);
    }
    LibraryFile(const LibraryFile&) = delete;
    LibraryFile& operator=(const LibraryFile&) = delete;
    ~LibraryFile() { munmap(const_cast<char*>(bytes.data()), bytes.size()); }
};
}

#if defined(FTL_OS_MACOS)
#include "os/macos/dylib.cpp"
#else
#include "os/linux/dylib.cpp"
#endif

namespace Ftl::Backend::Native {

using namespace IR;

// Objects embed runtime code. Changes to shared layouts or calling
// conventions require a new version even if the records stay the same.
constexpr StringView magic = target_os_macos ? "FTLC-A19" : target_is_x64 ? "FTLC-X07" : "FTLC-L07";
constexpr usize header_size = target_os_linux ? 32 : 28;
enum : u32 {
    Code = 1, Literal = 2, Zero = 4, Readonly = 8, External = 16, Weak = 32, Undefined = 64,
    Import = 128, Export = 256, Entry = 512, CExport = 1024, Tcb = 2048, TypeTag = 4096, Tls = 8192, Symbols = 16384,
    Fallback = 32768, Callback = 65536, Cxx = 131072, Label = 262144, TlsFreeLeaf = 524288
};
struct Symbol {
    u32 flags, align, name, len, data, size, first, count;
};
struct Startup {
    u32 priority, target;
};
struct SourceLine {
    u32 at, file, line;
};
struct Edge {
    u32 at, ref; // High byte: RelocKind. Data references are pointers.
    i64 addend;
    u32 target() const { return ref & 0xffffff; }
    RelocKind kind() const { return RelocKind(ref >> 24); }
};

void write(const char* path, LinkImage& img, Module& m) {
    String bytes;
    if (img.code_size) bytes.assign(reinterpret_cast<const char*>(img.code), img.code_size);
    Vec<Symbol> syms;
    Vec<Edge> edges;
    syms.reserve(m.funcs.size());
    edges.reserve(img.relocs.size());
    auto symbol = [&](u32 flags, StringView name) {
        u32 n = u32(syms.size());
        if (n >= (1u << 24)) fatal("too many symbols in a native unit");
        syms.push_back({flags, 1, u32(bytes.size()), u32(name.size()), 0, 0, 0, 0});
        bytes += name;
        return n;
    };
    UnorderedMap<Function*, u32> funcs;
    auto function = [&](Function* f) {
        auto [it, fresh] = funcs.try_emplace(f);
        if (!fresh) return it->second;
        u32 flags = Code;
        if (f->callback) flags |= Callback;
        if (f->c_export) flags |= CExport;
        if (f->external || f->undefined) flags |= External;
        // The signal-only entry omits the thread trampoline. Its local
        // specialization cannot serve a different unit's pthread_create.
        if (f->is_runtime && f->name == "__ftl_host_entry" && !f->undefined) flags &= ~External;
        // Inline coalescing and runtime fallback priority only apply to
        // definitions. An import is optional only for an explicit weak reference.
        if (!f->undefined && f->is_runtime && !f->user_body) flags |= Weak | Fallback;
        else if ((!f->undefined && f->weak_inline) || (f->attrs & FnAttr::Weak)) flags |= Weak;
        auto host = m.host_imports.find(f);
        if (host != m.host_imports.end() || (f->undefined && target_host_function(f->name)))
            flags = Code | Import | Weak | External;
        else if (f->undefined) flags |= Undefined;
        u32 n = it->second = symbol(flags, f->name);
        Symbol& s = syms[n];
        s.align = max(f->align, 16u);
        if (host != m.host_imports.end()) {
            s.data = u32(bytes.size());
            bytes += host->second.first, bytes += '\0', bytes += host->second.second;
            s.size = u32(bytes.size()) - s.data;
        }
        return n;
    };
    for (auto& [f, name] : m.host_exports) {
        auto& s = syms[function(f)];
        s.flags = Code | Export;
        s.name = u32(bytes.size()), s.len = u32(name.size()), bytes += name;
    }

    // A TU sees all declarations from its headers and the runtime prelude.
    // Retain public definitions, but only serialize private data reached from
    // code or initializers. The queue also handles cyclic initializers.
    Vec<u32> globals(m.globals.size(), ~0u), strings(m.strings.size(), ~0u), work;
    auto data = [&](bool literal, u32 k) {
        u32& n = (literal ? strings : globals)[k];
        if (n != ~0u) return n;
        if (literal) {
            const String& str = m.strings[k];
            n = symbol(Literal, {});
            syms[n].data = u32(bytes.size()), syms[n].size = u32(str.size()), bytes += str;
            return n;
        }
        const auto& g = m.globals[k];
        if (g.function) return n = function(g.function);
        u32 flags = g.zero ? Zero : g.readonly ? Readonly : 0;
        if (g.external || g.undefined) flags |= External;
        if (g.undefined) flags |= Undefined;
        if (g.is_runtime) flags |= Weak | Fallback;
        else if (g.weak) flags |= Weak;
        if (g.tls) flags |= Tls;
        if (g.c_export && !g.undefined && !g.tls) flags |= CExport;
        if (g.type_tag) flags |= TypeTag;
        if (i32(k) == img.tcb) flags = Tcb;
        n = symbol(flags, g.name);
        if (!g.undefined) work.push_back(k);
        return n;
    };
    for (u32 k = 0; k < m.globals.size(); ++k) {
        const auto& g = m.globals[k];
        // A function alias has no data definition. Emit its target with
        // the code, or when a live initializer actually takes its address.
        if (g.external && !g.undefined && !g.is_runtime && !g.function) data(false, k);
    }
    // A data label names a byte offset, including one past the last byte.
    // Keep the storage in one symbol even if the only reference is to a label.
    for (const auto& label : m.data_labels) {
        u32 base = data(false, label.global);
        u32 n = symbol(External | Label | (label.weak ? Weak : 0), label.name);
        syms[n].first = base;
        syms[n].data = label.offset;
    }
    usize r = 0;
    auto body = [&](u32 n, u32 from, u32 to) {
        u32 first = u32(edges.size());
        while (r < img.relocs.size() && img.relocs[r].at < to) {
            const Reloc& ref = img.relocs[r++];
            // Local labels in a switch table move with this body. An
            // image mark, by contrast, belongs to the final executable.
            if (ref.kind == RelocKind::Abs32Code || ref.kind == RelocKind::ImageMark) {
                edges.push_back({ref.at - from, u32(ref.kind) << 24 | (u32(ref.index) & 0xffffff),
                                 ref.addend - (ref.kind == RelocKind::Abs32Code ? from : 0)});
                continue;
            }
            u32 target = ref.func ? function(ref.func) : data(ref.is_string, ref.index);
            edges.push_back({ref.at - from, target | u32(ref.kind) << 24, ref.addend});
        }
        Symbol& s = syms[n];
        s.data = from, s.size = to - from;
        s.first = first, s.count = u32(edges.size()) - first;
    };
    // Codegen appends functions in module order. The first range is the
    // synthetic process entry or dyld initializer, if present.
    u32 from = 0, n = m.main || m.dylib_entry ? symbol(Code | Entry, {}) : ~0u;
    for (Function* f : m.funcs) {
        if (f->text_pos < 0) continue;
        if (n != ~0u) body(n, from, u32(f->text_pos));
        n = function(f), from = u32(f->text_pos);
        if (f->tls_free_leaf) syms[n].flags |= TlsFreeLeaf;
    }
    if (n != ~0u) body(n, from, u32(img.code_size));
    while (!work.empty()) {
        u32 k = take_back(work);
        auto& g = m.globals[k];
        u32 first = u32(edges.size());
        for (auto& ref : g.relocs)
            edges.push_back({ref.offset, data(ref.global_index < 0, ref.global_index < 0 ? ref.string_index : ref.global_index),
                             ref.addend});
        Symbol& s = syms[globals[k]];
        s.first = first, s.count = u32(edges.size()) - first;
        s.align = g.align, s.data = u32(bytes.size()), s.size = g.size;
        if (!g.zero) {
            bytes.append(reinterpret_cast<const char*>(g.data.data()), g.data.size());
            if (g.data.size() < g.size) bytes.append(g.size - g.data.size(), '\0');
        }
    }
    if (img.debug) {
        // Resolve expanded lines while this unit's include map is alive.
        // Store names once per file and PCs relative to the owning body.
        // The linker can discard or reorder bodies before emitting DWARF.
        UnorderedMap<StringView, u32> files;
        String cwd = current_dir();
        Vec<SourceLine> rows;
        for (const FuncDebug& d : img.funcs) {
            rows.clear();
            auto add = [&](u32 at, u32 expanded) {
                const char* path;
                u32 line;
                if (!diag_line_file(expanded & ~body_line_flag, &path, &line, true) || !path || !*path || *path == '<')
                    return;
                auto [it, fresh] = files.try_emplace(path, u32(bytes.size()));
                if (fresh) {
                    if (*path != '/' && !cwd.empty()) bytes += cwd, bytes += '/';
                    bytes += path, bytes += '\0';
                }
                rows.push_back({at, it->second, line});
            };
            // The first row is the declaration. The first instruction
            // at offset zero may already belong to a different line.
            add(0, d.func->decl_line);
            if (rows.empty()) continue;
            for (auto [at, line] : d.lines)
                if (at < d.end) add(at - d.start, line);
            Symbol& s = syms[symbol(Symbols | (img.cxx ? Cxx : 0), {})];
            s.first = funcs.at(d.func), s.count = u32(rows.size());
            s.data = u32(bytes.size()), s.size = d.end - d.start;
            bytes.append(reinterpret_cast<const char*>(rows.data()), rows.size() * sizeof(SourceLine));
        }
        if (files.empty()) symbol(Symbols, {});
    }
    String header(magic);
    put_le(header, u32(syms.size())), put_le(header, u32(edges.size()));
    put_le(header, u32(m.startup.size())), put_le(header, img.startup_at);
    if constexpr (target_os_linux) put_le(header, img.dynamic_entry), put_le(header, u32(img.pie) | u32(m.dlopen) << 1);
    else put_le(header, u32(m.darwin_blocks));
    for (auto [priority, f] : m.startup)
        put_le(header, priority), put_le(header, funcs.at(f));
    auto view = [](const auto& v) { return StringView(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(v[0])); };
    if (m.object_bytes) {
        m.object_bytes->reserve(header.size() + view(syms).size() + view(edges).size() + bytes.size());
        for (StringView part : {StringView(header), view(syms), view(edges), StringView(bytes)}) *m.object_bytes += part;
        return;
    }
#if defined(FTL_OS_MACOS)
    String note = macho_object_note(header.size() + view(syms).size() + view(edges).size() + bytes.size());
#else
    StringView note;
#endif
    write_output_file(path, {note, header, view(syms), view(edges), bytes}, false);
}

struct Unit;
struct Node {
    Unit* unit;
    Symbol sym;
    Function* fn = nullptr;
    i32 index = -1;
    u32 pos = 0;
    bool live = false, scheduled = false;
    StringView name() const;
    // Most calls never need an IR node. Keep the full descriptor for host
    // bindings, symbols and function pointers only.
    Function* function() {
        if (!fn) {
            fn = arena().make<Function>();
            fn->name = name(), fn->text_pos = pos;
        }
        return fn;
    }
};
// Most template and runtime definitions will lose to an earlier object.
// Borrow the packed tables, materializing only live private symbols and
// one node per public name. memcpy also works for unaligned snapshots.
template <class T> struct Records {
    const char* data = nullptr;
    T operator[](u32 k) const {
        T v;
        std::memcpy(&v, data + sizeof(T) * k, sizeof(T));
        return v;
    }
};
struct Unit {
    Records<Startup> startup;
    Records<Symbol> syms;
    Records<Edge> edges;
    Vec<Node*> nodes, exports;
    StringView bytes;
    u32 ne, ni, startup_at, dynamic_entry = 0;
    bool pie = false, dlopen = false, blocks = false;
    const char* read(StringView in) {
#if defined(FTL_OS_MACOS)
        in = macho_payload(in);
#endif
        if (!in.starts_with(magic) && in.starts_with("FTLC-"))
            return "incompatible Triac object version or target, rebuild --separate objects and archives";
        if (!in.starts_with(magic) || in.size() < header_size) return "invalid native unit";
        u32 ns = get_le<u32>(in, 8);
        ne = get_le<u32>(in, 12);
        ni = get_le<u32>(in, 16), startup_at = get_le<u32>(in, 20);
        if constexpr (target_os_linux) {
            dynamic_entry = get_le<u32>(in, 24);
            u32 flags = get_le<u32>(in, 28);
            pie = flags & 1, dlopen = flags & 2;
        } else blocks = get_le<u32>(in, 24);
        usize to_syms = header_size + ni * sizeof(Startup);
        usize to_edges = to_syms + ns * sizeof(Symbol), end = to_edges + ne * sizeof(Edge);
        if (end > in.size()) return "truncated native unit";
        startup.data = in.data() + header_size;
        syms.data = in.data() + to_syms, edges.data = in.data() + to_edges;
        bytes = in.substr(end);
        nodes.resize(ns, nullptr);
        return nullptr;
    }
    Node* get(u32 k) {
        Node*& n = nodes[k];
        if (!n) n = arena().make<Node>(), n->unit = this, n->sym = syms[k];
        return n;
    }
};
StringView Node::name() const { return unit->bytes.substr(sym.name, sym.len); }

// One mutable binding per public name, regardless of which input
// arrives first. All Unit addresses remain stable and their order is
// the link order. A background reader can leave holes for dirty inputs.
struct Index {
    Vec<Unit> objects;
    Definitions defs;
    Node* entry = nullptr;
    String error;
    bool symbols = false, foreign = false;
    usize total = 0, edge_count = 0, data_count = 0;
    explicit Index(usize count) : objects(count) {}

    enum Rank { Missing, Library, Coalesced, Strong };
    static Rank rank(u32 flags) {
        return flags & Undefined ? Missing : flags & Fallback ? Library : flags & Weak ? Coalesced : Strong;
    }
    // The parser owns diagnostics while this can run on the reader.
    // Return a link error to be reported after the two threads join.
    String bind(usize k, StringView bytes) {
        Unit& u = objects[k];
        if (auto err = u.read(bytes)) return err;
        total += u.bytes.size();
        edge_count += u.ne;
        for (u32 i = 0; i < u.nodes.size(); ++i) {
            Symbol s = u.syms[i];
            u32 flags = s.flags;
            if (flags & Symbols) { symbols = true; continue; }
            data_count += !(flags & Code);
            if (flags & Entry) {
                if (entry) return "multiple definitions of main";
                entry = u.get(i);
            }
            if (flags & Export) u.exports.push_back(u.get(i)), foreign = true;
            if ((flags & Import) && s.size) foreign = true;
            if (!(flags & External)) continue;
            if (usize(s.name) + s.len > u.bytes.size()) return "truncated native symbol";
            StringView name = u.bytes.substr(s.name, s.len);
            auto [it, fresh] = defs.try_emplace(name, nullptr);
            if (fresh) { it->second = u.get(i); continue; }
            Node* n = u.nodes[i] = it->second;
            // Break weak ties by input position, never by arrival time.
            Rank next = rank(flags), prev = rank(n->sym.flags);
            if (next == Strong && prev == Strong) return "multiple definitions of '" + String(name) + "'";
            // A different unit can take the address of this definition.
            u32 callback = (n->sym.flags | flags) & Callback;
            if (next > prev || (next == prev && &u < n->unit)) n->unit = &u, n->sym = s;
            n->sym.flags |= callback;
        }
        return {};
    }
    bool link(const char* path, const Vec<StringView>& units, const NativeOptions& options, bool try_link);
};

bool Index::link(const char* path, const Vec<StringView>& units, const NativeOptions& options, bool try_link) {
    if (!error.empty()) fatal("{}", error);
    Vec<Pair<u32, Node*>> init;
    for (usize k = 0; k < units.size(); ++k) {
        Unit& u = objects[k];
        if (!u.syms.data)
            if (auto err = bind(k, units[k]); !err.empty()) fatal("{}", err);
        // A shared helper can be requested by many units. Local initializer
        // functions are distinct, even when they have the same priority.
        for (u32 i = 0; i < u.ni; ++i) {
            auto [priority, target] = u.startup[i];
            if (target >= u.nodes.size()) fatal("invalid native initializer");
            Node* n = u.get(target);
            if (!exchange(n->scheduled, true)) init.push_back({priority, n});
        }
    }
    if (!entry) fatal("no definition of 'main'");
    Vec<Node*> live;
    Module m;
    LinkImage img;
#if defined(FTL_OS_MACOS)
    img.dylib_output = options.dylib_output;
    bool dylib = !img.dylib_output.name.empty();
#endif
    img.pie = options.pie;
    if (img.pie)
        for (const Unit& u : objects)
            if (!u.pie) fatal("-pie requires --separate objects compiled with -pie");
    Dylibs libs(options.dylibs);
#if defined(FTL_OS_MACOS)
    // Code that only receives Blocks can still call Block_copy or dispatch.
    // Preserve the implicit SDK dependency even on an object-only link.
    if (any_of(objects, &Unit::blocks)) libs.add(String(options.sdk) + "/usr/lib/libSystem.tbd");
#elif defined(FTL_OS_LINUX)
    // The dynamic linker fills the runtime's dlfcn and pthread slots.
    // Request the pre-glibc 2.34 sonames too, without needing a sysroot
    // just to enable -fdlopen. Explicit libraries retain lookup priority.
    if (!options.no_dlopen && (options.dlopen || any_of(objects, &Unit::dlopen)))
        for (StringView name : {"libdl.so.2", "libpthread.so.0"})
            if (none_of(libs.ids, [&](const auto& id) { return id.name == name; })) libs.ids.push_back({name, {}});
#endif
    img.dylib_ids = libs.ids;
    img.rpaths = options.rpaths;
    img.interpreter = options.interpreter;
    // Archive and source definitions have already won their names. Only
    // look up live unresolved references, once per coalesced symbol. The
    // first matching library supplies the import.
    auto resolve = [&](Node* n) {
        StringView library = libs.lookup(n->name(), defs);
        if (library.empty()) return false;
        if (n->sym.flags & Tls) fatal("importing thread-local '{}' is unsupported", n->name());
        n->live = true;
        n->sym.flags = (n->sym.flags & ~Undefined) | Import;
#if defined(FTL_OS_LINUX)
        if (!(n->sym.flags & Code)) {
            if (!libs.data_size) fatal("cannot create a copy relocation for imported data '{}'", n->name());
            n->sym.size = libs.data_size;
        }
#endif
        Function* f = n->function();
        f->undefined = true, f->text_pos = -1;
        m.host_imports[f] = {String(library), String(n->name())};
        return true;
    };
    img.symbols = symbols;
    img.relocs.reserve(edge_count);
    m.globals.reserve(data_count);
    String text;
    text.reserve(total);
    u32 insert_at = entry->unit->startup_at;
    // Assign a position the first time a symbol becomes reachable. Both
    // ends of a branch are then known immediately, even for recursion.
    auto place = [&](Node* n) {
        n->live = true;
        live.push_back(n);
        Symbol& s = n->sym;
        if (usize(s.first) + s.count > n->unit->ne || usize(s.name) + s.len > n->unit->bytes.size()
            || (!(s.flags & Zero) && usize(s.data) + s.size > n->unit->bytes.size()))
            fatal("truncated native symbol");
        StringView data = n->unit->bytes.substr(s.data, s.flags & Zero ? 0 : s.size);
        if (s.flags & Code) {
            if (s.flags & Import) {
                Function* f = n->function();
                f->undefined = true, f->text_pos = -1;
                if (!data.empty()) {
                    usize sep = data.find('\0');
                    m.host_imports[f] = {String(data.substr(0, sep)), String(data.substr(sep + 1))};
                }
                return;
            }
#if defined(FTL_ARCH_A64)
            img.branches.before(text, s.size, s.align);
#endif
            img.code_align = max(img.code_align, s.align);
            text.append((-text.size()) & (s.align - 1), '\0');
            n->pos = u32(text.size());
            if (img.symbols || debug_env().syms) m.funcs.push_back(n->function());
            text += data;
        } else if (s.flags & Literal) {
            n->index = i32(m.strings.size());
            m.strings.emplace_back(data);
        } else {
            n->index = i32(m.globals.size());
            Global& g = m.globals.emplace_back();
            g.name = n->name();
            g.align = s.align, g.size = s.size;
            g.zero = s.flags & Zero, g.readonly = s.flags & Readonly, g.tls = s.flags & Tls;
            g.data.assign(data.begin(), data.end());
            // Exception type numbers are local while parsing. The coalesced
            // symbol supplies a unique nonzero identity for the final image.
            if (s.flags & TypeTag) {
                u32 tag = u32(n->index) + 1;
                g.zero = false, g.readonly = true;
                g.data.resize(4);
                std::memcpy(g.data.data(), &tag, 4);
            }
            if (s.flags & Tcb) img.tcb = n->index;
        }
    };
    place(entry);
    auto patch_call = [&](u32 at, u32 to, i64 addend = 0) {
#if defined(FTL_ARCH_A64)
        img.branches.patch(text.data(), at, to);
#else
        i64 disp = to + addend - i64(at + 4);
        if (disp != i32(disp)) fatal("text too large for 32-bit calls");
        i32 value = i32(disp);
        std::memcpy(text.data() + at, &value, 4);
#endif
    };
    // Codegen marks the point after runtime setup and before restoring
    // main's arguments. Equal priorities retain link order.
    constexpr u32 call_size = target_is_x64 ? 5 : 4;
    const u32 inserted = u32(init.size() * call_size);
    if (!init.empty()) {
        if (!insert_at || insert_at > text.size() || (!target_is_x64 && insert_at % 4))
            fatal("invalid native startup offset");
        std::ranges::stable_sort(init, {}, &Pair<u32, Node*>::first);
        text.insert(insert_at, inserted, '\0');
        for (usize k = 0; k < init.size(); ++k) {
            Node* n = init[k].second;
            if ((n->sym.flags & (Code | Undefined | Import)) != Code) fatal("invalid native initializer");
            place(n);
            u32 at = insert_at + u32(k * call_size);
            if constexpr (target_is_x64) text[at++] = char(0xe8); // CALL rel32
            else text[at + 3] = char(0x94); // BL
            patch_call(at, n->pos);
        }
    }
#if defined(FTL_OS_MACOS)
    // A foreign pthread needs a thread block only when a callback can
    // use TLS or call other code. Guard the function address so all uses
    // of &f agree and direct calls need no check.
    // The runtime's own pthread hooks manage their thread blocks themselves.
    // --live partitions a closed program after parsing. It has no native
    // callback ABI and does not request the foreign-thread runtime.
    auto attach = defs.find("__ftl_tls_enter");
    bool callbacks = attach != defs.end() && (dylib || foreign || !libs.ids.empty() || defs.contains("__darwin_dlsym"));
    Node* slot = nullptr;
    auto address = [&](Node* n) {
        if (n->fn && n->fn->text_pos != n->pos) return n->fn;
        if (!callbacks || !(n->sym.flags & (Callback | Export)) || (n->sym.flags & (Import | Fallback | TlsFreeLeaf)))
            return n->function();
        Node* enter = attach->second;
        if (!slot) {
            auto it = defs.find("__ftl_tls_slot");
            if (it == defs.end()) fatal("missing Darwin TLS slot");
            slot = it->second;
            if (!slot->live) place(slot);
            if (!enter->live) place(enter);
        }
        using namespace A64;
        Function* fn = arena().make<Function>();
        img.branches.before(text, 10 * 4, 4);
        fn->text_pos = i64(text.size());
        auto emit = [&](u32 word) { put_le(text, word); };
        auto branch = [&](u32 word, u32 target) {
            usize at = text.size();
            emit(word);
            img.branches.patch(text.data(), u32(at), target);
        };
        emit(mrs_tpidrro(16));
        emit(logic_imm(Logic::And, 1, 16, 16, u32(bitmask_imm(~u64{7}, 1))));
        img.relocs.push_back({u32(text.size()), RelocKind::A64PagePair, false, slot->index});
        emit(0x90000000u | 17);
        emit(ldst_uimm(3, 1, false, 17, 17, 0));
        emit(ldst_reg(3, 1, false, 16, 16, 17));
        emit(cbnz(1, 16, 16));
        emit(ldst_pre(3, 0, false, LR, SP, -16));
        branch(bl(0), enter->pos);
        emit(ldst_post(3, 1, false, LR, SP, 16));
        branch(b(0), n->pos);
        n->fn = fn; // Export and address relocations must agree.
        return fn;
    };
#else
    auto address = [](Node* n) { return n->function(); };
#endif
    for (Unit& u : objects)
        for (Node* n : u.exports) {
            place(n);
            m.host_exports.push_back({address(n), String(n->name())});
        }
#if defined(FTL_OS_MACOS)
    // Only the winning definition is public. Reuse the callback veneer for
    // dlsym and &f, leaving ordinary calls inside the image direct.
    if (dylib) for (auto& [name, n] : defs) {
        if (!(n->sym.flags & CExport)) continue;
        if (!n->live) place(n);
        if (n->sym.flags & Code) {
            n->sym.flags |= Export;
            m.host_exports.push_back({address(n), String(name)});
        } else img.data_exports.push_back({n->index, String(name)});
    }
#endif
    for (usize i = 0; i < live.size(); ++i) {
        Node* n = live[i];
        for (u32 k = 0; k < n->sym.count; ++k) {
            Edge r = n->unit->edges[n->sym.first + k];
            u32 at = n->pos + r.at;
            if (n == entry && at >= insert_at) at += inserted;
            if (r.kind() == RelocKind::Abs32Code || r.kind() == RelocKind::ImageMark) {
                if (usize(r.at) + 4 > n->sym.size) fatal("invalid native relocation");
                img.relocs.push_back({at, r.kind(), false, i32(r.target()),
                                      r.addend + (r.kind() == RelocKind::Abs32Code ? n->pos : 0)});
                continue;
            }
            bool pair = r.kind() == RelocKind::A64MovAbs32 || r.kind() == RelocKind::A64MovTpOff32;
#if defined(FTL_OS_MACOS)
            pair |= r.kind() == RelocKind::A64PagePair;
#endif
            if (r.target() >= n->unit->nodes.size() || usize(r.at) + ((n->sym.flags & Code) && !pair ? 4 : 8) > n->sym.size)
                fatal("invalid native relocation");
            Node* d = n->unit->get(r.target());
            if (d->sym.flags & Label) {
                if (d->sym.first >= d->unit->nodes.size()) fatal("invalid native data label");
                Node* base = d->unit->get(d->sym.first);
                if ((base->sym.flags & (Label | Code | Undefined)) || d->sym.data > base->sym.size)
                    fatal("invalid native data label '{}'", d->name());
                r.addend += d->sym.data;
                d = base;
            }
            if (!d->live) {
                if (!(d->sym.flags & Undefined)) place(d);
                else if (!resolve(d)) {
                    // Weakness belongs to the reference. A strong reference in
                    // another unit must still diagnose the missing definition.
                    if (!(n->sym.flags & (Code | Zero)) && (n->unit->syms[r.target()].flags & Weak)) {
                        auto& g = m.globals[n->index];
                        std::memcpy(g.data.data() + r.at, &r.addend, target_ptr_size);
                        continue;
                    }
                    if (try_link) return false; // A new edge may require expanding a cached unit's roots.
                    fatal("undefined symbol '{}' used by '{}'", d->name(), n->name());
                }
            }
            bool str = d->sym.flags & Literal;
            bool call = (n->sym.flags & Code) && (r.kind() == RelocKind::A64Call26
                || r.kind() == RelocKind::CallRel32 || r.kind() == RelocKind::CallRel32Off);
            // Both a function address and imported data denote symbols
            // without storage in this image. Mark the latter and imported
            // function pointers for dyld binding instead of local rebasing.
            if ((d->sym.flags & (Code | Import)) && !call && d->index < 0) {
                Function* target = address(d);
                d->index = i32(m.globals.size());
                Global& alias = m.globals.emplace_back();
                alias.function = target;
                alias.undefined = d->sym.flags & Import;
                if (!(d->sym.flags & Code)) alias.size = d->sym.size;
            }
            if (n->sym.flags & Code) {
                if (call && !(d->sym.flags & Import)) patch_call(at, d->pos, r.addend);
                else img.relocs.push_back({at, r.kind(), str, d->index, r.addend, call ? d->fn : nullptr});
            } else {
                m.globals[n->index].relocs.push_back({r.at, str ? d->index : -1, str ? -1 : d->index, r.addend});
            }
        }
    }
    if (img.tcb < 0) fatal("missing native entry thread block");
#if defined(FTL_OS_LINUX)
    // Only the final link knows whether the kernel or the dynamic loader
    // will start the program. The latter already owns the thread pointer.
    if (!img.dylib_ids.empty()) {
        img.dynamic_entry = entry->unit->dynamic_entry;
        Function* start = arena().make<Function>();
        start->name = "__libc_start_main", start->undefined = true;
        m.host_imports[start] = {"libc.so.6", start->name};
        append_dynamic_start(text, img, start);
    } else if (img.pie) append_relocator(text, img, m);
#endif
    if (symbols) {
        img.cxx = false;
        for (Unit& u : objects) for (u32 i = 0; i < u.nodes.size(); ++i) {
            Symbol s = u.syms[i];
            if (!(s.flags & Symbols) || !s.count) continue;
            if (s.first >= u.nodes.size() || s.data + sizeof(SourceLine) * s.count > u.bytes.size())
                fatal("truncated native line table");
            Node* n = u.nodes[s.first];
            if (!n || !n->live || n->unit != &u) continue;
            if ((n->sym.flags & (Code | Import)) != Code || s.size > n->sym.size) fatal("invalid native line owner");
            // A callback's public address may now point at an entry veneer.
            // The original function and its lines still start at n->pos.
            FuncDebug& d = img.funcs.emplace_back();
            d.func = n->function();
            if (d.func->text_pos != n->pos)
                d.func = *std::ranges::lower_bound(m.funcs, n->pos, {}, &Function::text_pos);
            if (!(n->sym.flags & External)) d.func->attrs |= FnAttr::Internal;
            d.start = d.entry = n->pos, d.end = n->pos + s.size;
            Records<SourceLine> rows{u.bytes.data() + s.data};
            for (u32 j = 0; j < s.count; ++j) {
                auto [at, file, line] = rows[j];
                if (u.bytes.find('\0', file) == StringView::npos) fatal("invalid native source path");
                const char* name = u.bytes.data() + file;
                img.sources.push_back({name, line});
                if (!j) {
                    d.func->decl_line = u32(img.sources.size());
                    if (!img.input || n->name() == "main") img.input = name;
                } else d.lines.push_back({n->pos + at, u32(img.sources.size())});
            }
            img.debug = true, img.cxx |= bool(s.flags & Cxx);
        }
    }
    img.code = reinterpret_cast<u8*>(text.data()), img.code_size = text.size();
    write_executable(path, img, m);
    return true;
}
}

namespace Ftl::Backend {
// Apple indexes only Mach-O symbols. Index our definitions directly and
// follow unresolved names transitively, so an unselected member cannot
// contribute a constructor. Preserve archive order for the selected ones.
void select_native_members(Vec<StringView>& units, const Vec<StringView>& members) {
    Native::Unit u;
    UnorderedMap<StringView, usize> provider;
    Vec<StringView> wanted = {"main"};
    Vec<u8> taken(members.size());
    usize linked = members.size();
    auto scan = [&](StringView bytes, usize k) {
        if (auto err = u.read(bytes)) fatal("{}", err);
        for (u32 i = 0; i < u.nodes.size(); ++i) {
            auto s = u.syms[i];
            if (!(s.flags & Native::External)) continue;
            if (usize(s.name) + s.len > u.bytes.size()) fatal("truncated native symbol");
            StringView name = u.bytes.substr(s.name, s.len);
            // A call has a separate undefined symbol. Runtime data is
            // emitted only when referenced and carries its own fallback
            // value, so that record is also the request for a provider.
            if ((s.flags & Native::Undefined) || (s.flags & (Native::Fallback | Native::Code)) == Native::Fallback) {
                if (k == linked) wanted.push_back(name);
            } else if (!(s.flags & Native::Fallback)) {
                // A libc fallback must not prevent extraction of the
                // project's implementation, including ordinary weak ones.
                if (k == linked) provider[name] = linked;
                else provider.try_emplace(name, k);
            }
        }
    };
    for (usize k = 0; k < members.size(); ++k) scan(members[k], k);
    for (StringView bytes : units) scan(bytes, linked);
    for (usize i = 0; i < wanted.size(); ++i) {
        auto it = provider.find(wanted[i]);
        if (it == provider.end() || it->second == linked) continue;
        usize k = it->second;
        taken[k] = 1;
        scan(members[k], linked);
    }
    for (usize k = 0; k < members.size(); ++k)
        if (taken[k]) units.push_back(members[k]);
}

NativeLink::NativeLink() = default;
NativeLink::~NativeLink() = default;

void NativeLink::prepare(const Vec<String>& objects) {
    index = std::make_unique<Native::Index>(objects.size());
    for (usize i = 0; i < objects.size(); ++i)
        if (!objects[i].empty()) {
            index->error = index->bind(i, objects[i]);
            if (!index->error.empty()) break;
        }
}

bool NativeLink::write(const char* path, const Vec<StringView>& units, NativeOptions options, bool try_link) {
    auto ready = std::move(index);
    if (ready) return ready->link(path, units, options, try_link);
    return Native::Index(units.size()).link(path, units, options, try_link);
}
}
