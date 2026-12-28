// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "arch/a64/a64_asm.h"

namespace Ftl::Backend {

// B and BL reach [-128 MiB, 128 MiB). Native links resolve most calls while
// appending code. Leave room between bodies so adding a relay never moves a
// resolved address, a debug row or a branch inside a function.
class DarwinBranches {
    static constexpr u32 stride = 120u << 20, capacity = 256u << 10;
    struct Island {
        u32 next, end;
        UnorderedMap<u32, u32> entries;
    };
    Vec<Island> islands;
    usize limit = stride;

    static bool fits(i64 d) { return d >= -(1 << 27) && d < (1 << 27); }

    // Choose the furthest reachable relay toward the destination. Check the
    // actual slot even on a hit: an earlier slot can be just out of reach
    // when branching backwards. Each relay is a B, preserving LR and all
    // argument registers for calls, tail calls and jumps to dyld stubs.
    u32 relay(u8* code, u32 from, u32 to) {
        Island* best = nullptr;
        u32 dest = from;
        for (auto& island : islands) {
            auto it = island.entries.find(to);
            u32 slot = it == island.entries.end() ? island.next : it->second;
            if (slot == island.end || !fits(i64(slot) - from)) continue;
            if (to > from ? slot > dest : slot < dest) best = &island, dest = slot;
        }
        if (!best) fatal("no reachable arm64 branch island between functions");
        if (dest != best->next) return dest;
        best->next += 4;
        best->entries.emplace(to, dest);
        u32 next = fits(i64(to) - dest) ? to : relay(code, dest, to);
        u32 word = A64::b(i64(next) - dest);
        std::memcpy(code + dest, &word, 4);
        return dest;
    }

   public:
    template <class Buffer> void before(Buffer& text, usize size, u32 align) {
        // The assembler appends words and the object linker appends bytes.
        // Branch displacements and all island offsets use bytes in both.
        constexpr usize width = sizeof(typename Buffer::value_type);
        usize start = text.size() * width;
        if (start + size + align - 1 <= limit) return;
        text.resize(text.size() + capacity / width);
        islands.push_back({u32(start), u32(start + capacity), {}});
        limit = start + capacity + stride;
    }

    void patch(void* text, u32 from, u32 to) {
        auto* code = static_cast<u8*>(text);
        if (!fits(i64(to) - from)) to = relay(code, from, to);
        u32 word;
        std::memcpy(&word, code + from, 4);
        // Bit 31 distinguishes the original BL from a tail B.
        word = (word & 0x80000000u) | A64::b(i64(to) - from);
        std::memcpy(code + from, &word, 4);
    }
};

}
