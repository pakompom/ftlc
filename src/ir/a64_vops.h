// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "support/common.h"

namespace Ftl::IR::Neon {

// VOp carries the AArch64 instruction with its register fields empty.
// For DUP and INS the lowest set bit in imm5 gives the element width.
// Use byte offsets throughout so a swizzle can group several lanes.
constexpr u32 lane(u32 size, u32 offset) { return (2 * offset + size) << 16; }
constexpr u32 lane_size(u32 op) {
    u32 field = op >> 16 & 31;
    return field & -field;
}
constexpr u32 lane_offset(u32 op) { return ((op >> 16 & 31) - lane_size(op)) / 2; }
constexpr u32 extract(u32 size, u32 offset) { return 0x5E000400 | lane(size, offset); }
constexpr u32 insert(u32 size, u32 dst, u32 src) { return 0x6E000400 | lane(size, dst) | src << 11; }
constexpr bool is_insert(u32 op) { return (op & 0xFFE08400) == 0x6E000400; }
constexpr u32 bsl = 0x6E601C00;

}
