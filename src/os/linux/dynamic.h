// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// A dynamic executable keeps FTLC's small code model. Calls still target
// text in this image and instructions can still name global data directly.
// Only ld.so touches the jump slots and populates imported data in BSS.
struct Dynamic {
    StringView interpreter = target_is_x64 ? "/lib64/ld-linux-x86-64.so.2" : "/lib/ld-linux-aarch64.so.1";
    static constexpr usize stub = target_is_x64 ? 6 : 12;
    enum Kind { Call, Copy, Hook, ExportData };
    struct Symbol {
        StringView name;
        Kind kind;
        u32 target; // text position for a function, global index otherwise
    };
    Vec<Symbol> symbols;
    Vec<Pair<u32, u32>> relative;
    String plt;
    usize calls = 0, exports = 0;
    u64 got = 0, hash = 0, sym = 0, str = 0, str_size = 0, rela = 0, dynamic = 0, size = 0;
    u64 versym = 0, verneed = 0;
    u32 needs = 0;
    bool tls = false;

    Dynamic(LinkImage& img, Module& m, const Vec<u8>& live) {
        if (!img.interpreter.empty()) interpreter = img.interpreter;
        auto function = [&](Function* f) {
            if (f->text_pos >= 0) return;
            f->text_pos = i64(img.code_size + calls++ * stub);
            symbols.push_back({m.host_imports.at(f).second, Call, u32(f->text_pos)});
        };
        for (auto& r : img.relocs)
            if (r.func && m.host_imports.contains(r.func)) function(r.func);
        for (u32 i = 0; i < m.globals.size(); ++i) {
            if (!live[i]) continue;
            Global& g = m.globals[i];
            tls |= g.tls;
            if (g.undefined && g.function) {
                if (!g.size) function(g.function);
                else {
                    symbols.push_back({m.host_imports.at(g.function).second, Copy, i});
                    g.align = 64;
                }
            }
            // Native and standalone objects use the same runtime. Only a
            // hosted link supplies glibc's thread and process entry points.
            constexpr StringView prefix = "__ftl_linux_";
            if (g.name.starts_with(prefix) && g.size == 8)
                symbols.push_back({StringView(g.name).substr(prefix.size()), Hook, i});
            // glibc writes __environ, while user code reads its public
            // alias environ. Give both the same slot, including before main.
            if (g.name == "environ" && g.size == 8 && g.zero && !g.tls) {
                symbols.push_back({"__environ", ExportData, i});
                symbols.push_back({"environ", ExportData, i});
                exports += 2;
            }
            // Library callbacks may run on threads created outside our runtime.
            if (g.name == "__libc_single_threaded" && g.size == 1) g.zero = true;
            if (g.name == "__ftl_threaded" && g.size == 4) {
                g.zero = false;
                g.data.assign(4, 0), g.data[0] = 1;
            }
            if (!img.pie || g.zero) continue;
            for (auto& r : g.relocs) relative.push_back({i, r.offset});
            if (tls_info(g)) relative.push_back({i, 0}), relative.push_back({i, 16});
        }
    }

    // Reserve all linker tables before laying out writable data. Only the
    // relocation targets and copy symbols depend on the final BSS addresses.
    void layout(Vec<u8>& buf, u64 base, u64 text, const LinkImage& img) {
        auto here = [&] { return base + buf.size(); };
        auto put = [&](u64 a, u64 b) {
            usize at = buf.size();
            buf.resize(at + 16);
            std::memcpy(&buf[at], &a, 8), std::memcpy(&buf[at + 8], &b, 8);
        };
        while (here() % 8) buf.push_back(0);
        got = here();
        buf.resize(buf.size() + calls * 8);
        plt.reserve(calls * stub);
        for (usize i = 0; i < calls; ++i) {
            u64 slot = got + 8 * i, pc = text + img.code_size + plt.size();
            if constexpr (target_is_x64) {
                if (slot - pc > INT32_MAX) fatal("import table too far from code");
                plt += "\xff\x25"; // jmp *slot(%rip)
                put_le(plt, u32(slot - pc - 6));
            } else {
                u64 pages = (slot >> 12) - (pc >> 12);
                if (pages >= 1u << 20) fatal("import table too far from code");
                put_le(plt, 0x90000010u | u32(pages & 3) << 29 | u32(pages >> 2) << 5); // adrp x16
                put_le(plt, 0xf9400210u | u32(slot & 4095) << 7); // ldr x16, [x16, #off]
                put_le(plt, 0xd61f0200u); // br x16
            }
        }
        // The loader looks up definitions using the executable's SysV
        // hash. An imported function stays SHN_UNDEF, but its nonzero
        // st_value makes the stub its canonical address on both sides.
        hash = here();
        u32 n = u32(symbols.size() + 1), buckets = n | 1;
        Vec<u32> words(2 + buckets + n);
        words[0] = buckets, words[1] = n;
        String strings(1, '\0');
        auto intern = [&](StringView name) {
            u32 i = u32(strings.size());
            strings += name, strings += '\0';
            return i;
        };
        buf.resize(buf.size() + words.size() * 4);
        while (here() % 8) buf.push_back(0);
        sym = here();
        buf.resize(buf.size() + 24 * n);
        auto elf_hash = [](StringView name) {
            u32 h = 0;
            for (u8 c : name) {
                h = (h << 4) + c;
                h = (h ^ ((h & 0xf0000000) >> 24)) & 0x0fffffff;
            }
            return h;
        };
        for (u32 i = 1; i < n; ++i) {
            const Symbol& s = symbols[i - 1];
            u32 h = elf_hash(s.name);
            words[2 + buckets + i] = exchange(words[2 + h % buckets], i);
            u32 name = intern(s.name);
            auto* p = &buf[sym - base + i * 24];
            std::memcpy(p, &name, 4);
            bool data = s.kind == Copy || s.kind == ExportData;
            p[4] = data ? 0x11 : 0x12; // GLOBAL + OBJECT/FUNC
            p[6] = data ? 3 : 0; // .bss or SHN_UNDEF
            if (s.kind == Call) {
                u64 value = text + s.target;
                std::memcpy(p + 8, &value, 8);
            }
        }
        std::memcpy(&buf[hash - base], words.data(), words.size() * 4);
        Vec<u32> needed;
        bool libc = false;
        // For an unversioned reference ld.so can bind the oldest ABI,
        // even though our lookup selected the default (foo@@VERSION).
        // Assign one executable-local index per (library, version) pair.
        UnorderedMap<StringView, u16> indices;
        Vec<u32> records;
        u16 next = 2; // 0 is local, 1 is unversioned
        usize previous = 0;
        for (auto& lib : img.dylib_ids) {
            needed.push_back(intern(lib.name));
            libc |= lib.name == "libc.so.6";
            if (lib.versions.empty()) continue;
            usize start = records.size();
            if (needs++) records[previous + 3] = u32(start - previous) * 4;
            previous = start;
            records.insert(records.end(), {1, needed.back(), 16, 0}); // Elf64_Verneed
            UnorderedMap<StringView, u16> local;
            for (auto [name, version] : lib.versions) {
                auto [it, fresh] = local.try_emplace(version, next);
                if (fresh) {
                    if (next >= 0x7fff) fatal("too many imported symbol versions");
                    records[start] += 1 << 16; // vn_cnt
                    records.insert(records.end(), {elf_hash(version), u32(next++) << 16, intern(version), 16});
                }
                indices.emplace(name, it->second);
            }
            records.back() = 0; // final Elf64_Vernaux.vna_next
        }
        if (!libc) needed.push_back(intern("libc.so.6"));
        String search;
        for (const String& dir : img.rpaths) {
            if (!search.empty()) search += ':';
            search += dir;
        }
        u32 runpath = search.empty() ? 0 : intern(search);
        str = here(), str_size = strings.size();
        buf.insert(buf.end(), strings.begin(), strings.end());
        if (needs) {
            if (here() % 2) buf.push_back(0);
            versym = here();
            buf.resize(buf.size() + 2 * n);
            for (u32 i = 1; i < n; ++i) {
                auto it = indices.find(symbols[i - 1].name);
                u16 v = it == indices.end() ? 1 : it->second;
                std::memcpy(&buf[versym - base + 2 * i], &v, 2);
            }
            while (here() % 8) buf.push_back(0);
            verneed = here();
            buf.resize(buf.size() + 4 * records.size());
            std::memcpy(&buf[verneed - base], records.data(), 4 * records.size());
        }
        while (here() % 8) buf.push_back(0);
        rela = here();
        buf.resize(buf.size() + 24 * (relative.size() + symbols.size() - exports));
        dynamic = here();
        for (u32 lib : needed) put(1, lib); // DT_NEEDED
        if (runpath) put(29, runpath); // DT_RUNPATH
        put(4, hash), put(5, str), put(6, sym), put(10, str_size), put(11, 24);
        if (needs) put(0x6ffffff0, versym), put(0x6ffffffe, verneed), put(0x6fffffff, needs);
        put(7, rela), put(8, dynamic - rela), put(9, 24);
        put(21, 0); // DT_DEBUG: ld.so provides the loaded library list to debuggers.
        put(30, 8), put(0x6ffffffb, img.pie ? 0x08000001 : 1); // BIND_NOW, DF_1_PIE
        put(0, 0);
        size = here() - dynamic;
    }

    template<class At>
    void relocate(const Module& m, const Vec<u64>& addr, At at) const {
        u8* p = at(rela);
        auto fix = [&](u64 where, u64 info, u64 add = 0) {
            std::memcpy(p, &where, 8), std::memcpy(p + 8, &info, 8), std::memcpy(p + 16, &add, 8);
            p += 24;
        };
        for (auto [i, offset] : relative) {
            u64 where = addr[i] + offset, value;
            std::memcpy(&value, at(where), 8);
            fix(where, target_is_x64 ? 8 : 1027, value);
        }
        u64 slot = got;
        for (usize i = 0; i < symbols.size(); ++i) {
            const Symbol& s = symbols[i];
            u64 info = u64(i + 1) << 32;
            if (s.kind == Call) fix(slot, info | (target_is_x64 ? 7 : 1026)), slot += 8;
            else if (s.kind == Hook) fix(addr[s.target], info | (target_is_x64 ? 6 : 1025));
            else {
                u8* entry = at(sym + (i + 1) * 24);
                u64 size = m.globals[s.target].size;
                std::memcpy(entry + 8, &addr[s.target], 8), std::memcpy(entry + 16, &size, 8);
                if (s.kind == Copy) fix(addr[s.target], info | (target_is_x64 ? 5 : 1024));
            }
        }
    }
};
