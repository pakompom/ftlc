// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

namespace Ftl::IR {

// A multiply can take either factor from a lane. INS can copy a lane
// directly, even when the scalar read and write cross register banks.
static bool neon_by_element(Inst* i, u32 op) {
    u32 indexed = Neon::indexed_mul(op);
    if (!indexed && !Neon::is_insert(op)) return false;
    u32 width = indexed ? (op & Neon::fp64 ? 8 : 4) : Neon::lane_size(op);
    usize last = i->ops.size() - 1;
    auto fold = [&](usize k) {
        Inst* v = i->ops[k];
        u32 offset = 0;
        if (v->op == Op::Splat && !v->imm && ty_size(v->mem) == width) {
            v = v->ops[0];
            // Keep constants eligible for vector immediates and literal loads.
            if (v->op == Op::FConst || is_int_ty(v->ty)) return false;
        }
        if (v->op == Op::VOp) {
            if (Neon::is_raw(v->imm)) {
                u32 word = Neon::word(v->imm);
                if (Neon::lane_size(word) == width
                    && (Neon::is_dup(word) || (Neon::is_extract(word) && !is_vec_ty(v->ty)))) {
                    offset = Neon::lane_offset(word);
                    v = v->ops[0];
                }
            } else if (auto form = neon_form(v->imm); form.kind == NeonForm::DupLane && (1u << form.lane) == width) {
                offset = (v->imm >> vop_imm_shift & 255) * width;
                v = v->ops[0];
            }
        }
        if (v == i->ops[k]) return false;
        set_imm(i, Neon::raw(indexed ? indexed | Neon::mul_index(offset) : Neon::insert(width, Neon::lane_offset(op), offset)));
        if (k != last) set_operand(i, k, i->ops[last]);
        set_operand(i, last, v);
        return true;
    };
    return fold(last) || (indexed && fold(last - 1));
}

bool select_neon_operands(const Module& m, Function& f) {
    bool any = false;
    for (Inst* i : insts_of(f)) {
        if (i->op != Op::VOp || i->ops.size() < 2) continue;
        bool raw = Neon::is_raw(i->imm);
        NeonForm n = neon_form(i->imm);
        if (raw || n.kind == NeonForm::Bin)
            any |= neon_by_element(i, raw ? Neon::word(i->imm) : n.word);
        if (n.kind != NeonForm::ShiftVar && n.kind != NeonForm::ShiftNeg) continue;
        const Inst* c = i->ops[1];
        u8 at[16];
        if (c->op == Op::VConst) std::memcpy(at, vconst_bytes(m, f, c), 16);
        else if (c->op == Op::Splat && !c->imm && c->ops[0]->is_const() && (c->mem == Ty::I32 || c->mem == Ty::I64))
            for (u32 k = 0, w = ty_size(c->mem); k < 16; ++k) at[k] = u8(u64(c->ops[0]->imm) >> (8 * (k % w)));
        else continue;
        u32 w = 1u << n.lane, count = at[0];
        bool same = count > 0 && count < 8 * w;
        for (u32 k = 0; k < 16; ++k) same &= at[k] == (k % w ? 0 : count);
        if (!same) continue;
        set_opcode(i, n.kind == NeonForm::ShiftVar ? Op::Shl : n.uns ? Op::Shr : Op::Sar);
        i->mem = w == 1 ? Ty::I8 : w == 2 ? Ty::I16 : w == 4 ? Ty::I32 : Ty::I64;
        set_imm(i, 0);
        set_operand(i, 1, IRBuilder(f).entry_const(Ty::I32, count));
        any = true;
    }
    return any;
}

}
