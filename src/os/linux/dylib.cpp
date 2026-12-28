// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Ftl::Backend::Native {
struct Node;
using Definitions = UnorderedMap<StringView, Node*>;

// Read only the ELF link interface. Lookups use the library's own hash
// table, avoiding both loading it into the compiler and building a second
// index of every exported name on each edit.
struct Dylib {
    StringView file, soname, syms, names, versions, buckets, chains;
    u32 first = 0;

    Dylib(const String& path, bool by_name) {
        int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        struct stat st{};
        if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || !st.st_size)
            fatal("cannot read shared library '{}'", path);
        void* p = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (p == MAP_FAILED) fatal("cannot map shared library '{}'", path);
        file = StringView(static_cast<const char*>(p), st.st_size);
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
        StringView dynamic, hash;
        for (usize i = 1; i < count; ++i) {
            usize at = off + 64 * i;
            switch (get_le<u32>(file, at + 4)) {
                case 6: dynamic = section(i); break;
                case 11: syms = section(i), names = section(get_le<u32>(file, at + 40)); break;
                case 0x6fffffff: versions = section(i); break; // SHT_GNU_versym
                case 0x6ffffff6: hash = section(i); break; // SHT_GNU_HASH
            }
        }
        if (syms.empty() || syms.size() % 24 || names.empty() || names.back() ||
            (!versions.empty() && versions.size() / 2 < syms.size() / 24)) bad();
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
    ~Dylib() { munmap(const_cast<char*>(file.data()), file.size()); }

    bool lookup(StringView name, u32 hash, u32& size) const {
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
            if (!versions.empty() && (get_le<u16>(versions, i * 2) & 0x8000)) continue;
            if (name != StringView(names.data() + pos)) continue;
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

    explicit Dylibs(const Vec<LibraryPath>& paths) {
        for (const auto& input : paths) {
            auto lib = std::make_unique<Dylib>(input.path, input.by_name);
            if (any_of(ids, [&](const auto& id) { return id.name == lib->soname; })) continue;
            ids.push_back({lib->soname});
            files.push_back(std::move(lib));
        }
    }

    StringView lookup(StringView name, const Definitions&) {
        u32 hash = 5381;
        for (u8 c : name) hash = hash * 33 + c;
        for (const auto& file : files)
            if (file->lookup(name, hash, data_size)) return file->soname;
        return {};
    }
};

}
