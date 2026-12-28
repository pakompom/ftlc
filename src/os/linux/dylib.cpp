// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

namespace Ftl::Backend::Native {

// Read only the ELF link interface. Lookups use the library's own hash
// table, avoiding both loading it into the compiler and building a second
// index of every exported name on each edit.
struct Dylib {
    LibraryFile mapping;
    StringView soname, syms, names, versions, buckets, chains;
    Vec<StringView> version_names;
    u32 first = 0;

    Dylib(const String& path, bool by_name) : mapping(path) {
        StringView file = mapping.bytes;
        auto bad = [&] { fatal("invalid ELF shared library '{}'", path); };
        if (file.size() < 64 || !file.starts_with("\177ELF\2\1") || get_le<u16>(file, 16) != 3) bad();
        if (get_le<u16>(file, 18) != arch_info.elf_machine) fatal("'{}' is not a {} library", path, target_name());
        usize off = get_le<u64>(file, 40), count = get_le<u16>(file, 60);
        if (off > file.size() || 64 * count > file.size() - off || get_le<u16>(file, 58) != 64) bad();
        auto section = [&](usize i) {
            if (i >= count) bad();
            usize at = off + 64 * i, pos = get_le<u64>(file, at + 24), size = get_le<u64>(file, at + 32);
            if (pos > file.size() || size > file.size() - pos) bad();
            return file.substr(pos, size);
        };
        StringView dynamic, hash, defs;
        for (usize i = 1; i < count; ++i) {
            usize at = off + 64 * i;
            switch (get_le<u32>(file, at + 4)) {
                case 6: dynamic = section(i); break;
                case 11: syms = section(i), names = section(get_le<u32>(file, at + 40)); break;
                case 0x6ffffffd: defs = section(i); break; // SHT_GNU_verdef
                case 0x6fffffff: versions = section(i); break; // SHT_GNU_versym
                case 0x6ffffff6: hash = section(i); break; // SHT_GNU_HASH
            }
        }
        if (syms.empty() || syms.size() % 24 || names.empty() || names.back() ||
            (!versions.empty() && versions.size() / 2 < syms.size() / 24)) bad();
        // Version indices are local to the DSO. The first Verdaux names
        // the definition, any others are its parents.
        while (!defs.empty()) {
            if (defs.size() < 20) bad();
            u16 index = get_le<u16>(defs, 4);
            usize aux = get_le<u32>(defs, 12), next = get_le<u32>(defs, 16);
            if (aux < 20 || aux + 8 > defs.size() || next > defs.size() || (next && next < aux + 8)) bad();
            u32 pos = get_le<u32>(defs, aux);
            if (pos >= names.size() || !names[pos]) bad();
            if (version_names.size() <= index) version_names.resize(index + 1);
            version_names[index] = names.data() + pos;
            if (!next) break;
            defs.remove_prefix(next);
        }
        // Without DT_SONAME the loader gets either the literal operand
        // or, for -lfoo, a search name independent of the build directory.
        soname = path;
        if (by_name) soname.remove_prefix(soname.rfind('/') + 1);
        for (usize i = 0; i + 16 <= dynamic.size(); i += 16)
            if (get_le<u64>(dynamic, i) == 14) { // DT_SONAME
                usize pos = get_le<u64>(dynamic, i + 8);
                if (pos >= names.size() || !names[pos]) bad();
                soname = names.data() + pos;
                break;
            }
        if (!hash.empty()) {
            if (hash.size() < 16) bad();
            usize n = get_le<u32>(hash, 0), b = 16 + 8 * usize(get_le<u32>(hash, 8));
            first = get_le<u32>(hash, 4);
            if (!n || b + n * 4 > hash.size()) bad();
            buckets = hash.substr(b, n * 4);
            chains = hash.substr(b + n * 4);
        }
    }

    bool lookup(StringView name, u32 hash, u32& size, LinkImage::DylibId& id) const {
        // Older DSOs without GNU hash are uncommon. Their .dynsym still
        // lists the public definitions in an order-independent format.
        usize i = buckets.empty() ? 1 : get_le<u32>(buckets, hash % (buckets.size() / 4) * 4);
        bool last = false;
        for (; i && !last && i < syms.size() / 24; ++i) {
            if (!buckets.empty()) {
                if (i < first || i - first >= chains.size() / 4) break;
                u32 word = get_le<u32>(chains, (i - first) * 4);
                last = word & 1;
                if ((word ^ hash) >> 1) continue;
            }
            usize at = i * 24;
            u32 pos = get_le<u32>(syms, at);
            if (pos >= names.size() || !get_le<u16>(syms, at + 6) || !(u8(syms[at + 4]) >> 4)) continue;
            u8 visibility = syms[at + 5] & 3;
            if (visibility == 1 || visibility == 2) continue;
            u16 version = versions.empty() ? 1 : get_le<u16>(versions, i * 2);
            if (version & 0x8000) continue;
            if (name != StringView(names.data() + pos)) continue;
            if (version > 1) {
                if (version >= version_names.size() || version_names[version].empty())
                    fatal("missing version definition for '{}' in '{}'", name, soname);
                id.versions.emplace_back(name, version_names[version]);
            }
            u8 type = syms[at + 4] & 15;
            if (type == 6) fatal("importing thread-local '{}' is unsupported", name);
            u64 n = get_le<u64>(syms, at + 16);
            // Protected data must keep its address inside the library.
            // A copy in the executable would silently give it two values.
            size = (type == 0 || type == 1) && visibility != 3 && n <= UINT32_MAX ? u32(n) : 0;
            return true;
        }
        return false;
    }
};

struct Dylibs {
    Vec<Unique<Dylib>> files;
    Vec<LinkImage::DylibId> ids;
    u32 data_size = 0;

    explicit Dylibs(Span<const LibraryPath> paths) {
        for (const auto& input : paths) {
            auto lib = std::make_unique<Dylib>(input.path, input.by_name);
            if (any_of(ids, [&](const auto& id) { return id.name == lib->soname; })) continue;
            ids.push_back({lib->soname, {}});
            files.push_back(std::move(lib));
        }
    }

    StringView lookup(StringView name, const Definitions&) {
        u32 hash = 5381;
        for (u8 c : name) hash = hash * 33 + c;
        for (usize i = 0; i < files.size(); ++i)
            if (files[i]->lookup(name, hash, data_size, ids[i])) return ids[i].name;
        return {};
    }
};

}
