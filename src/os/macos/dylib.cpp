// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

// Read the link interface, never load the library into the compiler. A
// large binary is cheap on an edit: only its load commands and the paths
// to requested names in dyld's export trie have to be paged in.
namespace Ftl::Backend::Native {

struct Node;
using Definitions = UnorderedMap<StringView, Node*>;

struct Dylib {
    String path;
    usize provider;
    LinkImage::DylibId id;
    StringView mapping, trie, pending;
    UnorderedSet<StringView> symbols;
    Vec<StringView> reexports;

    Dylib(const String& input, usize ordinal) : path(input), provider(ordinal) {
        int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        struct stat st{};
        if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || !st.st_size)
            fatal("cannot read dynamic library '{}'", path);
        void* p = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (p == MAP_FAILED) fatal("cannot map dynamic library '{}'", path);
        mapping = StringView(static_cast<const char*>(p), st.st_size);
        if (path.ends_with(".tbd")) stub(mapping);
        else binary(mapping);
        if (id.name.empty()) bad();
    }
    ~Dylib() { munmap(const_cast<char*>(mapping.data()), mapping.size()); }
    [[noreturn]] void bad() const { fatal("invalid dynamic library '{}'", path); }
    [[noreturn]] void wrong_target() const { fatal("'{}' does not contain a macOS arm64 library", path); }

    // SDK text stubs group exports by platform. An umbrella like OpenGL
    // embeds several YAML documents for its re-exported libraries. Clients
    // bind all those symbols to the umbrella's two-level ordinal.
    void stub(StringView text, const Definitions* need = nullptr) {
        auto strip = [](StringView s) {
            auto padding = [](char c) { return u8(c) <= ' ' || c == '\'' || c == '"'; };
            while (!s.empty() && padding(s.front())) s.remove_prefix(1);
            while (!s.empty() && padding(s.back())) s.remove_suffix(1);
            return s;
        };
        auto cut = [](StringView& s, char c) {
            usize at = s.find(c);
            StringView value = s.substr(0, at);
            s.remove_prefix(at == StringView::npos ? s.size() : at + 1);
            return value;
        };
        auto version = [&](StringView s) {
            u32 v = 0;
            for (int k = 0; k < 3; ++k) {
                u32 n = 0;
                for (char c : cut(s, '.')) {
                    if (c < '0' || c > '9') bad();
                    n = 10 * n + u32(c - '0');
                }
                v = (v << 8) | n;
            }
            return v;
        };
        bool top = true, document = true, target = true, exporting = false;
        while (!text.empty()) {
            StringView tail = text;
            StringView line = cut(text, '\n');
            if (line.starts_with("---")) {
                top = document = id.name.empty(), target = true, exporting = false;
                continue;
            }
            StringView key = strip(cut(line, ':'));
            if (key.starts_with("- ")) key = strip(key.substr(2));
            StringView value = strip(line);
            if (key == "install-name") {
                if (top) id.name = value;
                else {
                    auto it = find(reexports, value);
                    document = it != reexports.end();
                    if (document) reexports.erase(it);
                }
            } else if (key == "current-version" && top) id.current = version(value);
            else if (key == "compatibility-version" && top) id.compat = version(value);
            else if (key == "platform" && top && !value.starts_with("macos")) wrong_target();
            else if (value.empty() && !key.empty()) {
                exporting = key == "exports" || key == "reexports";
                // A build may name a framework without referencing it. Its
                // install name suffices until a lookup reaches this file.
                if (exporting && !need) {
                    pending = tail;
                    return;
                }
            } else if (value.starts_with("[")) {
                text = tail.substr(value.data() - tail.data() + 1);
                usize end = text.find(']');
                if (end == StringView::npos) bad();
                StringView list = text.substr(0, end);
                text.remove_prefix(end + 1);
                bool targets = key == "targets" || key == "archs";
                bool names = exporting && (key == "symbols" || key == "weak-symbols" || key == "weak-def-symbols");
                if (targets) target = false;
                else if (!document || !target || (!names && key != "libraries" && key != "re-exports")) continue;
                while (!list.empty()) {
                    StringView s = strip(cut(list, ','));
                    if (targets)
                        target |= s == "arm64-macos" || s == "arm64e-macos" || s == "arm64" || s == "arm64e";
                    else if (!names) reexports.push_back(s);
                    // SDK frameworks can list tens of thousands of names.
                    // Only index names actually mentioned by our objects.
                    else if (s.starts_with('_') && need->contains(s.substr(1))) symbols.insert(s);
                }
                if (targets && !target && id.name.empty()) wrong_target();
            }
        }
    }

    void binary(StringView file) {
        constexpr u32 arm64 = 0x0100000c;
        // Universal headers are big-endian. All following offsets are
        // relative to the selected Mach-O slice, even in a fat binary.
        auto big = [&](usize at) { return std::byteswap(get_le<u32>(file, at)); };
        u32 magic = big(0);
        if (magic == 0xcafebabe || magic == 0xcafebabf) {
            bool wide = magic == 0xcafebabf;
            usize stride = wide ? 32 : 20, count = big(4), best = 0;
            if (8 + stride * count > file.size()) bad();
            for (usize k = 0; k < count; ++k) {
                usize at = 8 + k * stride;
                if (big(at) != arm64) continue;
                best = at;
                if ((big(at + 4) & 0xffffff) == 0) break;
            }
            if (!best) wrong_target();
            auto field = [&](usize at) -> u64 { return wide ? std::byteswap(get_le<u64>(file, at)) : big(at); };
            usize off = field(best + 8), len = field(best + (wide ? 16 : 12));
            if (off > file.size() || len > file.size() - off) bad();
            file = file.substr(off, len);
        }
        if (file.size() < 32 || get_le<u32>(file, 0) != 0xfeedfacf || get_le<u32>(file, 12) != 6) bad();
        if (get_le<u32>(file, 4) != arm64) wrong_target();
        usize end = 32 + usize(get_le<u32>(file, 20));
        if (end > file.size()) bad();
        for (usize at = 32; at < end;) {
            u32 cmd = get_le<u32>(file, at), size = get_le<u32>(file, at + 4);
            if (size < 8 || size > end - at) bad();
            if (cmd == 0xd || cmd == 0x8000001f) { // LC_ID_DYLIB or LC_REEXPORT_DYLIB
                usize p = get_le<u32>(file, at + 8);
                if (p < 24 || p >= size) bad();
                StringView s = file.substr(at + p, size - p);
                usize nul = s.find('\0');
                if (nul == StringView::npos) bad();
                if (cmd == 0xd) id = {s.substr(0, nul), get_le<u32>(file, at + 16), get_le<u32>(file, at + 20)};
                else reexports.push_back(s.substr(0, nul));
            } else if (cmd == 0x32 && get_le<u32>(file, at + 8) != 1) wrong_target(); // LC_BUILD_VERSION
            else if (cmd == 0x80000033 || (cmd & 0x7fffffff) == 0x22) {
                // LC_DYLD_EXPORTS_TRIE or the older LC_DYLD_INFO[_ONLY].
                usize p = cmd == 0x80000033 ? 8 : 40;
                if (size < p + 8) bad();
                usize off = get_le<u32>(file, at + p), len = get_le<u32>(file, at + p + 4);
                if (off + len > file.size()) bad();
                if (len) trie = file.substr(off, len);
            }
            at += size;
        }
    }

    bool has(StringView name, const Definitions& need) {
        if (!pending.empty()) stub(exchange(pending, StringView{}), &need);
        if (trie.empty()) return symbols.contains(name);
        usize p = 0;
        auto number = [&]() -> usize {
            usize v = 0;
            for (u32 shift = 0; shift < 35 && p < trie.size(); shift += 7) {
                u8 c = u8(trie[p++]);
                v |= usize(c & 127) << shift;
                if (c < 128) return v;
            }
            bad();
        };
        for (;;) {
            usize terminal = number();
            if (name.empty()) return terminal != 0;
            p += terminal;
            if (p >= trie.size()) bad();
            u32 children = u8(trie[p++]);
            for (;;) {
                if (!children--) return false;
                usize end = trie.find('\0', p);
                if (end == StringView::npos || end == p) bad();
                StringView edge = trie.substr(p, end - p);
                p = end + 1;
                usize next = number();
                if (name.starts_with(edge)) {
                    name.remove_prefix(edge.size());
                    p = next;
                    break;
                }
            }
        }
    }
};

struct Dylibs {
    Vec<Unique<Dylib>> files;
    Vec<LinkImage::DylibId> ids;
    usize expanded = 0;

    explicit Dylibs(const Vec<LibraryPath>& paths) {
        for (const auto& input : paths) {
            auto lib = std::make_unique<Dylib>(input.path, ids.size());
            if (any_of(ids, [&](const auto& id) { return id.name == lib->id.name; })) continue;
            ids.push_back(lib->id);
            files.push_back(std::move(lib));
        }
    }

    // Load external re-exports only after all direct inputs missed.
    // Nested exports keep their original umbrella's load command. Each
    // file gets one turn, even if two frameworks re-export each other.
    StringView lookup(StringView name, const Definitions& need) {
        if (files.empty()) return {};
        String symbol = "_" + String(name);
        usize k = 0;
        for (;;) {
            while (k < files.size()) {
                Dylib& file = *files[k++];
                if (file.has(symbol, need)) return ids[file.provider].name;
            }
            if (expanded == files.size()) return {};
            const Dylib& parent = *files[expanded++];
            for (StringView child : parent.reexports) {
                if (any_of(files, [&](const auto& f) { return f->id.name == child; })) continue;
                String path(child);
                if (child.starts_with("@loader_path/") || child.starts_with("@rpath/"))
                    path = parent.path.substr(0, parent.path.rfind('/') + 1) + path.substr(path.find('/') + 1);
                else if (parent.path.ends_with(".tbd") && child.starts_with('/')) {
                    usize root = min(parent.path.find("/System/Library/"), parent.path.find("/usr/lib/"));
                    if (root == String::npos) continue;
                    if (path.ends_with(".dylib")) path.resize(path.size() - 6);
                    path = parent.path.substr(0, root) + path + ".tbd";
                }
                if (!access(path.c_str(), R_OK)) files.push_back(std::make_unique<Dylib>(path, parent.provider));
            }
        }
    }
};

}
