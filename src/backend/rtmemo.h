// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "backend/backend.h"

namespace Ftl::Backend {

// mkembed stores one immutable, sorted table. Backends own the code
// format and rebind its relocations to the module being compiled.
namespace {
struct RtMemoEntry {
    u64 lo, hi;
    u32 at, size;
};
#ifdef FTLC_RTMEMO_IMAGE
#define FTLC_RTMEMO_INC "rtmemo.inc"
#include FTLC_RTMEMO_INC
#else
constexpr char rtmemo_digest[] = "";
constexpr RtMemoEntry rtmemo_entries[1] = {};
constexpr usize rtmemo_count = 0;
constexpr char rtmemo_bytes[] = "";
constexpr u64 rtmemo_names[1] = {};
constexpr usize rtmemo_name_count = 0;
#endif
#include "ftlc_src_digest.h"
}

FuncMemo* func_memo = nullptr;

void FuncMemo::init() {
    record.clear(), image = verify = false;
    disk.clear();
    hits = 0;
    if constexpr (target_is_x64)
        if (const char* d = std::getenv("FTLC_OPTMEMO"); d && *d)
            disk = String(d) + "/" + String(FTLC_SRC_DIGEST).substr(0, 16) + "/";
    if (const char* r = std::getenv("FTLC_RTMEMO_RECORD"); r && *r) {
        record = r;
        write_file_atomically(record + "/digest", FTLC_SRC_DIGEST, true);
    }
    const char* v = std::getenv("FTLC_RTMEMO_VERIFY");
    verify = v && *v && std::strcmp(v, "0") != 0;
    image = rtmemo_count && std::strcmp(rtmemo_digest, FTLC_SRC_DIGEST) == 0;
}

static u64 memo_name(const IR::Function& f, int level) { return Hasher().add(f.name).add_u64(u64(level)).finish().lo; }

static StringView runtime_code(Hash128 k) {
    const RtMemoEntry* end = rtmemo_entries + rtmemo_count;
    const RtMemoEntry* e = std::lower_bound(rtmemo_entries, end, k, [](const RtMemoEntry& x, Hash128 k) {
        return x.hi != k.hi ? x.hi < k.hi : x.lo < k.lo;
    });
    if (e == end || e->lo != k.lo || e->hi != k.hi) return {};
    return {rtmemo_bytes + e->at, e->size};
}

static void record_runtime_code(const String& dir, u64 name, Hash128 key, StringView code) {
    write_file_atomically(dir + "/" + key.hex() + "." + hash128(code).hex(), code, true);
    write_file_atomically(dir + "/name-" + Hash128{name, 0}.hex().substr(16), key.hex(), true);
}

}
