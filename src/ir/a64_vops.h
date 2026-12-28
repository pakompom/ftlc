// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include <bit>
#include "support/common.h"

namespace Ftl::IR::Neon {

// The vectorizer uses portable VOp encodings (including vop_neon).
// Exact ACLE instructions and late lane selections already have an A64
// instruction word. Tag it outside the shared VOp fields so neither
// instruction selection nor constant folding can decode it a second time.
constexpr i64 raw_tag = i64{1} << 56;
constexpr i64 raw(u32 word) { return raw_tag | word; }
constexpr bool is_raw(i64 enc) { return (enc & raw_tag) != 0; }
constexpr u32 word(i64 enc) { return u32(enc); }

constexpr u32 fadd = 0x4E20D400, fsub = 0x4EA0D400, fmul = 0x6E20DC00, fdiv = 0x6E20FC00;
constexpr u32 fmla = 0x4E20CC00, fmls = 0x4EA0CC00, fp64 = 1u << 22;
constexpr u32 orr = 0x4EA01C00, bsl = 0x6E601C00, bit = 0x6EA01C00, bif = 0x6EE01C00;
// Width in bytes of the narrower element, in either direction.
constexpr u32 ushll(u32 bytes) { return 0x2F00A400 | (bytes * 8) << 16; }
constexpr u32 xtn(u32 bytes) { return 0x0E212800 | u32(std::countr_zero(bytes)) << 22; }

// Indexed multiply splits the byte offset across H and L. The precision
// bit is shared with the all-lanes form.
constexpr u32 indexed_mul(u32 op) {
    switch (op & ~fp64) {
        case fmul: return 0x4F809000 | (op & fp64);
        case fmla: return 0x4F801000 | (op & fp64);
        case fmls: return 0x4F805000 | (op & fp64);
        default: return 0;
    }
}
constexpr u32 mul_index(u32 offset) { return (offset & 4) << 19 | (offset & 8) << 8; }

// For DUP and INS the lowest set bit in imm5 gives the element width.
// Use byte offsets throughout so a swizzle can group several lanes.
constexpr u32 lane(u32 size, u32 offset) { return (2 * offset + size) << 16; }
constexpr u32 lane_size(u32 op) {
    u32 field = op >> 16 & 31;
    return field & -field;
}
constexpr u32 lane_offset(u32 op) { return ((op >> 16 & 31) - lane_size(op)) / 2; }
constexpr u32 dup(u32 size, u32 offset) { return 0x4E000400 | lane(size, offset); }
constexpr u32 extract(u32 size, u32 offset) { return 0x5E000400 | lane(size, offset); }
constexpr bool is_dup(u32 op) { return (op & 0xFFE0FFFF) == dup(0, 0); }
constexpr bool is_extract(u32 op) {
    return (op & 0xFFE0FFFF) == extract(0, 0) || (op & 0xBFE0EFFF) == 0x0E002C00;
}
// UMOV into a W register also clears the upper half of X. Only SMOV
// needs the result width independently of the source element size.
constexpr u32 extract_gpr(u32 size, u32 offset, u32 result, bool sign) {
    bool extend = sign && size < result;
    return (extend ? 0x0E002C00 : 0x0E003C00) | u32((extend ? result : size) == 8) << 30 | lane(size, offset);
}
constexpr u32 insert(u32 size, u32 dst, u32 src) { return 0x6E000400 | lane(size, dst) | src << 11; }
constexpr u32 insert_gpr(u32 size, u32 dst) { return 0x4E001C00 | lane(size, dst); }
constexpr bool is_insert(u32 op) {
    return (op & 0xFFE08400) == 0x6E000400 || (op & 0xFFE0FFFF) == 0x4E001C00;
}

}
