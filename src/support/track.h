// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include <dirent.h>
#include <mutex>
#include <sys/stat.h>
#if defined(__APPLE__) && !defined(__FTLC__)
#define st_mtim st_mtimespec
#define st_ctim st_ctimespec
#endif

#include "support/hash.h"

namespace Ftl::Track {

enum Kind : char { Read = 'R', Probe = 'P', Identity = 'I', Canon = 'C', Dir = 'D', Folded = 'F', Env = 'E' };

struct Entry {
    Kind kind;
    String path;
    String value;
};

inline String stat_sig(const struct stat& st, bool settled) {
    if (!S_ISREG(st.st_mode)) return "";
    i64 m = i64(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec;
    i64 c = i64(st.st_ctim.tv_sec) * 1000000000 + st.st_ctim.tv_nsec;
    if (settled) {
        struct timespec now;
        clock_gettime(CLOCK_REALTIME, &now);
        i64 n = i64(now.tv_sec) * 1000000000 + now.tv_nsec;
        if (m > n - 1000000000 || c > n - 1000000000) return "";
    }
    return std::to_string(st.st_dev) + ":" + std::to_string(st.st_ino) + ":" + std::to_string(st.st_size) + ":"
        + std::to_string(m) + ":" + std::to_string(c);
}

inline String stat_sig(const char* path, bool settled) {
    struct stat st;
    return stat(path, &st) == 0 ? stat_sig(st, settled) : String();
}

struct Recorder {
    std::mutex mu;
    Vec<Entry> entries;
    UnorderedMap<String, usize> index;
    const char* uncacheable = nullptr;
    // Optional input from a warm dependency scan. The graph owns the
    // paths and stamps until compilation finishes.
    struct Header { String bytes; StringView stamp; };
    UnorderedMap<StringView, Header> headers;
    UnorderedMap<StringView, StringView> identities;
};

inline Recorder* recorder = nullptr;

inline void add(Kind k, StringView path, String value) {
    Recorder* r = recorder;
    if (!r) return;
    std::lock_guard<std::mutex> g(r->mu);
    String key;
    key.reserve(path.size() + 1);
    key += char(k);
    key += path;
    auto [it, fresh] = r->index.try_emplace(std::move(key), r->entries.size());
    if (fresh) r->entries.push_back({k, String(path), std::move(value)});
    else if (r->entries[it->second].value != value && !r->uncacheable)
        r->uncacheable = "an input changed while it was read";
}

inline StringView env_value(const String& name) {
    const char* value = std::getenv(name.c_str());
    return value ? value : "";
}

inline String probe_value(const char* path) {
    struct stat st;
    if (stat(path, &st) != 0) return "-";
    if (S_ISDIR(st.st_mode)) return "d";
    if (!S_ISREG(st.st_mode)) return "o";
    return "f" + std::to_string(u64(st.st_size));
}

// Track case-insensitive matches per unit name so new units invalidate
// cached lookups while unrelated output files do not.
using Directories = StringMap<StringMap<String>>;
inline String folded_name(Directories& dirs, const String& dir, const String& lower) {
    auto [it, fresh] = dirs.try_emplace(dir);
    auto& names = it->second;
    if (fresh) {
        if (DIR* d = opendir(dir.c_str())) {
            while (struct dirent* e = readdir(d)) {
                String key(e->d_name);
                for (char& c : key)
                    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                String& entry = names[key];
                if (entry.empty() || entry > e->d_name) entry = e->d_name;
            }
            closedir(d);
        }
    }
    auto found = names.find(lower);
    return found == names.end() ? String() : found->second;
}

// The include expander uses file identity for #pragma once. One stat
// answers both "was this found?" and "is this an earlier include?".
// Track that same answer so aliases behave identically with caching on.
inline String identity(const char* path, usize* size = nullptr, int at = -1, const char* rel = nullptr) {
    struct stat st;
    if (at == -2 || (at >= 0 ? fstatat(at, rel, &st, 0) : stat(path, &st)) != 0 || S_ISDIR(st.st_mode)) return {};
    if (size && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size < (i64{1} << 31)) *size = usize(st.st_size);
    return std::to_string(st.st_dev) + ':' + std::to_string(st.st_ino);
}

inline String dir_value(const char* path) {
    DIR* d = opendir(path);
    if (!d) return "-";
    Vec<String> names;
    while (struct dirent* e = readdir(d)) names.push_back(e->d_name);
    closedir(d);
    std::sort(names.begin(), names.end());
    Hasher h;
    for (const String& n : names) {
        struct stat st;
        String p = String(path) + "/" + n;
        char kind = lstat(p.c_str(), &st) != 0 ? '-' : S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : 'f';
        h.field(n).add(StringView(&kind, 1));
    }
    return h.finish().hex();
}

inline bool on() { return recorder != nullptr; }
inline String read_stamp(const struct stat& st) { return on() ? stat_sig(st, true) : String(); }
inline String read_value(StringView bytes, StringView stamp) {
    String v = hash128(bytes).hex();
    if (!stamp.empty()) v += '@', v += stamp;
    return v;
}
inline void read(StringView path, StringView bytes, StringView stamp) {
    if (on()) add(Read, path, read_value(bytes, stamp));
}
inline void probe(const String& path) {
    if (on()) add(Probe, path, probe_value(path.c_str()));
}
inline void canon(StringView path, StringView result) {
    if (on()) add(Canon, path, String(result));
}
inline void dir(const String& path) {
    if (on()) add(Dir, path, dir_value(path.c_str()));
}
inline void uncacheable(const char* why) {
    if (Recorder* r = recorder) {
        std::lock_guard<std::mutex> g(r->mu);
        if (!r->uncacheable) r->uncacheable = why;
    }
}

}
