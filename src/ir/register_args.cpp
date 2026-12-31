// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include "ir/passes.h"

#include "ir/a64_vops.h"
#include "ir/util.h"
#include "ir/x86_vops.h"

namespace Ftl::IR {

template <class Pieces>
static int word_bytes(const Pieces& ps, usize most) {
    if (!target_floats_in_own_registers || ps.size() < 2 || ps.size() > most) return 8;
    for (usize k = 0; k < ps.size(); ++k)
        if (ps[k].mem != Ty::F32 || usize(ps[k].offset) != 4 * k) return 8;
    return 4;
}
constexpr usize most_arg_words = 4, most_ret_words = 2;
template <class Pieces>
static int reg_words(const Pieces& ps, Ty* ty, bool* pair, usize most) {
    int bytes = word_bytes(ps, most);
    for (int w = 0; w < 4; ++w) ty[w] = Ty::None, pair[w] = false;
    if (ps.size() == 1 && ps[0].mem == Ty::V128) return ty[0] = Ty::V128, 1;
    int n = 0, nf32[4] = {}, nf64[4] = {}, nint[4] = {};
    bool wide[4] = {}, f32_odd[4] = {};
    for (const Function::RetPiece& p : ps) {
        int w = p.offset / bytes;
        n = max(n, w + 1);
        if (p.mem == Ty::F32) ++nf32[w], f32_odd[w] |= p.offset % bytes != 0;
        else if (p.mem == Ty::F64) ++nf64[w];
        else ++nint[w];
        wide[w] |= p.offset % 8 + ty_size(p.mem) > 4;
    }
    for (int w = 0; w < n; ++w) {
        if (!nint[w] && nf64[w] == 1 && !nf32[w]) ty[w] = Ty::F64;
        else if (!nint[w] && !nf64[w] && nf32[w] == 1 && !f32_odd[w]) ty[w] = Ty::F32;
        else if ((target_has_x86_vector_ops || target_has_neon) && !nint[w] && !nf64[w] && nf32[w] == 2) ty[w] = Ty::F64, pair[w] = true;
        else if (!nf32[w] && !nf64[w] && !nint[w]) ty[w] = Ty::I64;
        else ty[w] = wide[w] ? Ty::I64 : Ty::I32;
    }
    return n;
}

namespace {
Inst* float_lane(IRBuilder& ib, Inst* x) {
    Inst* s = ib.make(Op::Splat, Ty::V128, {x});
    s->mem = x->ty;
    set_imm(s, splat_low_any);
    return s;
}
Inst* low_lane(IRBuilder& ib, Inst* v, Ty t) {
    Inst* r = ib.make(Op::VToInt, t, {v});
    set_imm(r, i64(t == Ty::F32 ? VToIntKind::LowF32 : VToIntKind::LowF64));
    return r;
}
template <class Pieces>
void unpack_words(IRBuilder ib, const Pieces& ps, Inst** w, const Ty* wty, const bool* pair, Inst* base, usize most) {
    int bytes = word_bytes(ps, most);
    for (const Function::RetPiece& pc : ps) {
        int j = pc.offset / bytes;
        Inst* v = w[j];
        if (pc.mem == Ty::V128) {
            ib.store(pc.mem, base, v);
            continue;
        }
        if (pair[j]) {
            Inst* x = float_lane(ib, v);
            if (pc.offset % 8) {
                x = ib.make(Op::VOp, Ty::V128, {x, x});
                set_imm(x, x86_vop_shufps(target_has_neon ? 0x55 : 1));
            }
            v = low_lane(ib, x, Ty::F32);
        } else if (wty[j] != Ty::F32) {
            if (pc.offset % 8) v = ib.make(Op::Shr, wty[j], {v, ib.constant(wty[j], pc.offset % 8 * 8)});
            if (pc.mem == Ty::F64 && v->ty != Ty::F64) v = ib.make(Op::Bitcast, Ty::F64, {v});
            else if (pc.mem != Ty::I64 && v->ty == Ty::I64) v = ib.make(Op::Trunc, Ty::I32, {v});
            if (pc.mem == Ty::F32) v = ib.make(Op::Bitcast, Ty::F32, {v});
            if (pc.mem == Ty::I8) v = ib.make(pc.sign ? Op::SExt8 : Op::ZExt8, Ty::I32, {v});
            if (pc.mem == Ty::I16) v = ib.make(pc.sign ? Op::SExt16 : Op::ZExt16, Ty::I32, {v});
        }
        if (pc.mem == Ty::F32) v = ib.make(Op::FExt, Ty::F64, {v});
        ib.store(pc.mem, ib.offset(base, pc.offset), v);
    }
}
template <class Pieces>
void pack_words(
    IRBuilder ib, const Pieces& ps, Inst** w, const Ty* wty, const bool* pair, Inst* base, Inst* const* vals, usize most
) {
    int bytes = word_bytes(ps, most);
    w[0] = w[1] = w[2] = w[3] = nullptr;
    Inst* lo[4] = {};
    for (usize pi = 0; pi < ps.size(); ++pi) {
        const Function::RetPiece& p = ps[pi];
        int k = p.offset / bytes;
        if (p.mem == Ty::V128) {
            w[k] = vals ? vals[pi] : ib.load(p.mem, p.mem, base, false);
            continue;
        }
        bool sse = wty[k] == Ty::F32 || wty[k] == Ty::F64;
        Ty lt = p.mem == Ty::I64 || p.mem == Ty::F64 ? p.mem : p.mem == Ty::F32 ? Ty::F64 : Ty::I32;
        Inst* l = vals ? vals[pi] : ib.load(lt, p.mem, ib.offset(base, p.offset), p.sign);
        if (p.mem == Ty::F32) l = ib.make(Op::FTrunc, Ty::F32, {l});
        if (sse) {
            if (!pair[k]) {
                w[k] = l;
            } else if (!lo[k]) {
                lo[k] = l;
            } else {
                Inst *x = float_lane(ib, p.offset % 8 ? lo[k] : l), *y = float_lane(ib, p.offset % 8 ? l : lo[k]);
                Inst* u = ib.make(Op::VOp, Ty::V128, {x, y});
                set_imm(u, x86_vop_unpcklps);
                w[k] = low_lane(ib, u, Ty::F64);
            }
            continue;
        }
        if (l->ty == Ty::F32) l = ib.make(Op::Bitcast, Ty::I32, {l});
        if (l->ty == Ty::F64) l = ib.make(Op::Bitcast, Ty::I64, {l});
        if ((vals || p.sign) && p.mem == Ty::I8) l = ib.make(Op::ZExt8, Ty::I32, {l});
        if ((vals || p.sign) && p.mem == Ty::I16) l = ib.make(Op::ZExt16, Ty::I32, {l});
        if (wty[k] == Ty::I64 && l->ty == Ty::I32) l = ib.make(Op::ZExt, Ty::I64, {l});
        if (p.offset % 8) l = ib.make(Op::Shl, wty[k], {l, ib.constant(wty[k], p.offset % 8 * 8)});
        w[k] = w[k] ? ib.make(Op::Or, wty[k], {w[k], l}) : l;
    }
    for (int k = 0; k < 4; ++k)
        if (!w[k] && wty[k] != Ty::None) w[k] = ib.constant(wty[k], 0);
}
}

static bool only_addressed(const Function& f, usize k) {
    InstMap<u8> addr(f);
    auto is = [&](const Inst* i) { return addr[i] != 0; };
    for (bool grew = true; grew;) {
        grew = false;
        for (const Inst* i : insts_of(f))
            if (!is(i)
                && ((i->op == Op::Arg && usize(i->imm) == k)
                    || (i->op == Op::Add && i->ops[1]->is_const() && is(i->ops[0]))))
                addr[i] = 1, grew = true;
    }
    for (const Inst* i : insts_of(f))
        for (usize j = 0; j < i->ops.size(); ++j) {
            if (!is(i->ops[j])) continue;
            bool ok = ((i->op == Op::Load || i->op == Op::Store) && j == 0)
                      || (i->op == Op::MemCopy && j < 2)
                      || (i->op == Op::Add && j == 0 && i->ops[1]->is_const());
            if (!ok) return false;
        }
    return true;
}

void pass_in_registers(Module& m) {
    using Pieces = SmallVec<Function::RetPiece, 2>;
    struct Plan {
        Vec<Pieces> pieces;
        Vec<u8> align;
    };
    Vec<Plan> plans(m.funcs.size());
    bool any = false;
    for (usize fi = 0; fi < m.funcs.size(); ++fi) {
        Function& f = *m.funcs[fi];
        if (f.arg_pieces.empty() || f.blocks.empty() || f.dispatch_arg >= 0) continue;
        Plan& pl = plans[fi];
        pl.pieces.resize(f.params.size());
        pl.align.resize(f.params.size(), 8);
        for (const Function::ArgPiece& a : f.arg_pieces)
            if (a.param < f.params.size() && f.params[a.param] == Ty::I64) {
                pl.pieces[a.param].push_back(a.p);
                pl.align[a.param] = a.align;
            }
        for (usize k = 0; k < pl.pieces.size(); ++k)
            if (!pl.pieces[k].empty() && (pl.pieces[k].back().offset >= 16 || pl.align[k] > 16)
                && !only_addressed(f, k))
                pl.pieces[k].clear();
        for (;;) {
            int gi = 0, xi = 0;
            for (usize k = 0; k < f.params.size(); ++k) {
                Ty wt[4];
                bool pr[4];
                int n = pl.pieces[k].empty() ? 0 : reg_words(pl.pieces[k], wt, pr, most_arg_words);
                if (!n) wt[n++] = f.params[k];
                for (int j = 0; j < n; ++j) (wt[j] == Ty::F64 || wt[j] == Ty::F32 || is_vec_ty(wt[j]) ? xi : gi)++;
            }
            if (gi <= target_int_arg_regs && xi <= target_fp_arg_regs) break;
            usize k = f.params.size();
            while (k > 0 && pl.pieces[k - 1].empty()) --k;
            if (k == 0) break;
            pl.pieces[k - 1].clear();
        }
        if (std::ranges::all_of(pl.pieces, [](const Pieces& ps) { return ps.empty(); })) continue;
        f.byval_plan = i32(fi);
        any = true;
    }
    if (!any) return;
    for_each_function(m, m.funcs, [&](Function& f) {
        if (f.byval_plan >= 0) {
            const Plan& pl = plans[f.byval_plan];
            usize np = f.params.size();
            Vec<i64> start(np, 0);
            Vec<Ty> params;
            Vec<u8> restrict_params, no_capture;
            Vec<u32> deref_params;
            for (usize k = 0; k < np; ++k) {
                start[k] = i64(params.size());
                Ty wt[4];
                bool pr[4];
                int n = pl.pieces[k].empty() ? 0 : reg_words(pl.pieces[k], wt, pr, most_arg_words);
                auto push = [&](Ty t, bool keep) {
                    params.push_back(t);
                    if (k < f.restrict_params.size()) restrict_params.push_back(keep ? f.restrict_params[k] : u8{0});
                    if (k < f.no_capture.size()) no_capture.push_back(keep ? f.no_capture[k] : u8{0});
                    if (k < f.deref_params.size()) deref_params.push_back(keep ? f.deref_params[k] : 0u);
                };
                if (!n) push(f.params[k], true);
                for (int j = 0; j < n; ++j) push(wt[j], false);
            }
            Block* entry = f.blocks[0];
            Vec<Inst*> slot(np, nullptr);
            for (usize k = 0; k < np; ++k) {
                if (pl.pieces[k].empty()) continue;
                Inst* s = f.new_inst(Op::Alloca, ptr_ty);
                s->imm = 32;
                s->set_align(min<u32>(pl.align[k], 16));
                s->block = entry;
                slot[k] = s;
            }
            for (Inst* i : insts_of(f)) {
                if (usize k = usize(i->imm); i->op == Op::Arg && k < np)
                    slot[k] ? kill(i) : set_imm(i, start[k]);
                for (Inst* const& o : i->ops)
                    if (o->op == Op::Arg && o->dead)
                        set_operand(i, usize(&o - i->ops.data()), slot[o->imm]);
            }
            entry->erase_if([](const Inst* i) { return i->op == Op::Arg && i->dead; });
            usize at = entry->count_leading(Op::Arg);
            struct Words {
                usize k;
                Inst* w[4];
                Ty wt[4];
                bool pr[4];
            };
            Vec<Words> words_of;
            for (usize k = 0; k < np; ++k) {
                if (!slot[k]) continue;
                Words& ws = words_of.emplace_back(Words{.k = k});
                int n = reg_words(pl.pieces[k], ws.wt, ws.pr, most_arg_words);
                for (int j = 0; j < n; ++j) {
                    ws.w[j] = IRBuilder(f).at(entry, at).make(Op::Arg, ws.wt[j]);
                    set_imm(ws.w[j], start[k] + j);
                }
            }
            for (Words& ws : words_of) {
                entry->insert_at(at++, slot[ws.k]);
                unpack_words(IRBuilder(f).at(entry, at), pl.pieces[ws.k], ws.w, ws.wt, ws.pr, slot[ws.k], most_arg_words);
            }
            f.params = params;
            if (!f.restrict_params.empty()) f.restrict_params = restrict_params;
            if (!f.deref_params.empty()) f.deref_params = deref_params;
            if (!f.no_capture.empty()) f.no_capture = no_capture;
        }
        Vec<u32> uses;
        auto private_temp = [&](const Inst* t, const Inst* c) {
            return t->op == Op::Alloca && uses[t->id] == 2 && contains(c->ops, t);
        };
        auto copied_from = [&](Block* b, usize k, Inst* c, Inst* t, const Pieces& ps) -> Inst* {
            if (!private_temp(t, c)) return nullptr;
            for (usize q = k; q-- > 0;) {
                Inst* i = b->insts[q];
                if (i->op == Op::MemCopy && i->ops[0] == t) {
                    for (const Function::RetPiece& p : ps)
                        if (p.offset + ty_size(p.mem) > u64(i->imm)) return nullptr;
                    return i;
                }
                if (i->op == Op::MemCopy ? !private_temp(i->ops[0], c) : has_side_effects(i->op)) return nullptr;
            }
            return nullptr;
        };
        auto stored_values = [&](Block* b, usize k, Inst* c, Inst* t, const Pieces& ps, Inst** vals) {
            if (t->op != Op::Alloca || std::ranges::count(c->ops, t) != 1) return false;
            u32 need = uses[t->id] - 1, seen = 0;
            SmallVec<Inst*, 4> stores, adds;
            for (usize pi = 0; pi < ps.size(); ++pi) vals[pi] = nullptr;
            for (usize q = k; q-- > 0 && seen < need;) {
                Inst* i = b->insts[q];
                if (i->op == Op::Add && i->ops[0] == t) {
                    if (!contains(adds, i)) return false;
                    ++seen;
                    continue;
                }
                if (i->op != Op::Store) continue;
                Inst* a = i->ops[0];
                u64 off = 0;
                if (a != t) {
                    if (a->op != Op::Add || a->ops[0] != t || !a->ops[1]->is_const()
                        || uses[a->id] != 1)
                        continue;
                    off = u64(a->ops[1]->imm);
                }
                if (i->ops[1] == t || i->lifetime) return false;
                if (a == t) ++seen;
                else adds.push_back(a);
                stores.push_back(i);
                u64 end = off + ty_size(i->mem);
                for (usize pi = 0; pi < ps.size(); ++pi) {
                    const Function::RetPiece& p = ps[pi];
                    if (p.offset + ty_size(p.mem) <= off || end <= p.offset) continue;
                    if (p.offset != off || p.mem != i->mem) return false;
                    if (!vals[pi]) vals[pi] = i->ops[1];
                }
            }
            if (seen != need) return false;
            for (usize pi = 0; pi < ps.size(); ++pi) {
                Inst* v = vals[pi];
                Ty mem = ps[pi].mem;
                Ty want = mem == Ty::I64 || mem == Ty::V128                   ? mem
                          : mem == Ty::F64 || mem == Ty::F32                    ? Ty::F64
                          : mem == Ty::I32 || mem == Ty::I8 || mem == Ty::I16 ? Ty::I32
                                                                              : Ty::None;
                if (!v || want == Ty::None || v->ty != want) return false;
            }
            for (Inst* i : stores) kill(i);
            for (Inst* i : adds) kill(i);
            return true;
        };
        check_calls(f);
        if (none_of(f.calls, [](const Inst* c) { return c->callee && c->callee->byval_plan >= 0; })) return;
        for (Block* b : f.blocks) {
            bool erase = false;
            for (usize k = 0; k < b->insts.size(); ++k) {
                Inst* c = b->insts[k];
                if (c->op != Op::Call || !c->callee || c->callee->byval_plan < 0) continue;
                const Plan& pl = plans[c->callee->byval_plan];
                if (c->ops.size() != pl.pieces.size()) fatal("internal: pass_in_registers: call arity");
                if (uses.empty()) {
                    uses.resize(usize(f.next_id), 0);
                    for (Inst* i : insts_of(f))
                        for (Inst* o : i->ops)
                            if (o->op == Op::Alloca || o->op == Op::Add) ++uses[o->id];
                }
                OpList ops;
                usize at = k;
                for (usize j = 0; j < c->ops.size(); ++j) {
                    if (pl.pieces[j].empty()) {
                        ops.push_back(c->ops[j]);
                        continue;
                    }
                    Ty wt[4];
                    bool pr[4];
                    int n = reg_words(pl.pieces[j], wt, pr, most_arg_words);
                    Inst* w[4];
                    Inst* from = c->ops[j];
                    Inst* vals[16];
                    bool stored = false;
                    if (Inst* mc = copied_from(b, k, c, from, pl.pieces[j])) {
                        from = mc->ops[1];
                        kill(mc), erase = true;
                    } else if (pl.pieces[j].size() <= 16 && stored_values(b, k, c, from, pl.pieces[j], vals)) {
                        stored = erase = true;
                    }
                    pack_words(IRBuilder(f).at(b, at), pl.pieces[j], w, wt, pr, from, stored ? vals : nullptr,
                               most_arg_words);
                    for (int q = 0; q < n; ++q) ops.push_back(w[q]);
                }
                edit_ops(c, [&](OpList& o) { o = std::move(ops); });
                k = at;
            }
            if (erase)
                b->erase_if([](const Inst* i) {
                    return i->dead && (i->op == Op::MemCopy || i->op == Op::Store || i->op == Op::Add);
                });
        }
    });
    for (Function* f : m.funcs) f->byval_plan = -1;
}

namespace {

// Keep small vectors packed in memory, even when a native call uses
// wider registers. Only the low bits of each result lane are significant.
void darwin_small_vector(IRBuilder b, NativeArg a, Inst* base, Inst** words, bool load) {
    if (a.lane == Ty::I32) {
        Ty mem = a.count == 1 ? int_ty_of_width(a.payload) : Ty::I8;
        for (u32 j = 0; j < a.count; ++j) {
            Inst* p = b.offset(base, j);
            if (load) words[j] = b.load(Ty::I32, mem, p);
            else b.store(mem, p, words[j]);
        }
        return;
    }

    // Two or four lanes fill a D register. For example, uchar4 returns
    // in the low bytes of four halfwords. A single lane needs only a
    // bitwise move to or from s0, even when it holds an integer.
    u32 n = a.small_vector_lanes, packed = a.payload / n, wide = n == 1 ? packed : 8 / n;
    Ty mem = int_ty_of_width(a.payload);
    if (load) {
        Inst* v = b.make(Op::Bitcast, Ty::F32, {b.load(Ty::I32, mem, base)});
        for (u32 w = packed; w < wide; w *= 2) {
            v = b.make(Op::VOp, Ty::F64, {v});
            set_imm(v, Neon::raw(Neon::ushll(w)));
        }
        words[0] = v;
    } else {
        Inst* v = words[0];
        for (u32 w = wide; w > packed; w /= 2) {
            v = b.make(Op::VOp, Ty::F32, {v});
            set_imm(v, Neon::raw(Neon::xtn(w / 2)));
        }
        b.store(mem, base, b.make(Op::Bitcast, Ty::I32, {v}));
    }
}

// Each side of the ABI boundary sees an ordinary FTLC address for a
// by-value record up to this pass. Marshal that address to the same lanes
// for incoming arguments and outgoing results, and vice versa. A short
// last word must not read or overwrite adjacent bytes in the user's object.
void native_lanes(IRBuilder b, NativeArg a, Inst* base, Inst** words, bool load) {
    if (a.small_vector_lanes) return darwin_small_vector(b, a, base, words, load);
    for (u32 j = 0; j < a.count; ++j) {
        Ty lane = a.lane_at(j);
        u32 offset = j * ty_size(a.lane), width = ty_size(lane);
        if (offset + width <= a.payload) {
            Inst* p = b.offset(base, offset);
            // F32 memory normally has an F64 value in FTLC. Match those
            // accesses so scalar promotion can eliminate the copy slot.
            if (lane == Ty::F32) {
                if (load) words[j] = b.make(Op::FTrunc, Ty::F32, {b.load(Ty::F64, Ty::F32, p)});
                else b.store(Ty::F32, p, b.make(Op::FExt, Ty::F64, {words[j]}));
            } else if (load) words[j] = b.load(lane, lane, p);
            else b.store(lane, p, words[j]);
            continue;
        }
        // Only the integer convention has partial lanes.
        Inst* w = nullptr;
        u32 used = 0;
        for (Ty part : {Ty::I32, Ty::I16, Ty::I8}) {
            if (offset + used + ty_size(part) > a.payload) continue;
            Inst* p = b.offset(base, offset + used);
            if (load) {
                // Match the I32 values used by field stores so promotion can
                // forward them before packing the partial register.
                Inst* x = b.make(Op::ZExt, Ty::I64, {b.load(Ty::I32, part, p)});
                if (used) x = b.make(Op::Shl, Ty::I64, {x, b.constant(Ty::I64, used * 8)});
                w = w ? b.make(Op::Or, Ty::I64, {w, x}) : x;
            } else {
                Inst* x = words[j];
                if (used) x = b.make(Op::Shr, Ty::I64, {x, b.constant(Ty::I64, used * 8)});
                b.store(part, p, b.make(Op::Trunc, Ty::I32, {x}));
            }
            used += ty_size(part);
        }
        if (load) words[j] = w;
    }
}

void native_definition(Function& f) {
    const NativeABI& d = *f.native_abi;
    bool result = d.result.count != 0;
    // The dispatcher address is an operand, but never a user argument.
    // Remap it along with the actual parameters as words are inserted.
    Vec<u32> first(f.params.size(), 0);
    Vec<Ty> params;
    Vec<u8> restrict_params, no_capture;
    Vec<u32> deref_params;
    u64 written = 0;
    for (usize old = result, k = 0; k < d.args.size(); ++old) {
        const NativeArg& a = d.args[k];
        first[old] = u32(k);
        if (!a.payload && old < 64 && (f.written_params >> old & 1)) {
            if (k < 64) written |= u64{1} << k;
            else f.writes_other = true;
        }
        for (u32 j = 0; j < a.count; ++j) {
            params.push_back(a.payload ? a.lane_at(j) : f.params[old]);
            if (old < f.restrict_params.size()) restrict_params.push_back(a.payload ? 0 : f.restrict_params[old]);
            if (old < f.no_capture.size()) no_capture.push_back(a.payload ? 0 : f.no_capture[old]);
            if (old < f.deref_params.size()) deref_params.push_back(a.payload ? 0 : f.deref_params[old]);
        }
        k += a.count;
    }
    if (f.dispatch_arg >= 0) f.dispatch_arg = i8(first[f.dispatch_arg]);
    f.params = std::move(params);
    f.written_params = written;
    f.no_capture = std::move(no_capture);
    f.deref_params = std::move(deref_params);
    f.restrict_params = std::move(restrict_params);
    if (result) f.ret_ty = d.result.lane;
    if (target_is_x64 && d.sret) f.ret_ty = ptr_ty;
    if (f.blocks.empty()) return;

    Block* entry = f.blocks[0];
    Vec<Inst*> slots(first.size(), nullptr);
    Vec<Inst*> words(d.args.size(), nullptr);
    for (usize old = 0; old < first.size(); ++old) {
        bool ret = result && old == 0;
        NativeArg a = ret ? d.result : d.args[first[old]];
        if (!a.payload) continue;
        Inst* s = slots[old] = f.new_inst(Op::Alloca, ptr_ty);
        s->imm = a.payload;
        s->set_align(a.align);
    }
    for (Inst* i : insts_of(f)) {
        if (i->op == Op::Arg) {
            if (slots[i->imm]) kill(i);
            else set_imm(i, first[i->imm]);
        }
        for (usize k = 0; k < i->ops.size(); ++k)
            if (Inst* x = i->ops[k]; x->op == Op::Arg && x->dead) set_operand(i, k, slots[x->imm]);
    }
    entry->erase_if([](const Inst* i) { return i->op == Op::Arg && i->dead; });
    usize at = entry->count_leading(Op::Arg);
    IRBuilder ib = IRBuilder(f).at(entry, at);
    if (target_is_x64 && d.sret) {
        // SysV echoes the caller's hidden result address in RAX, including
        // when invoked as a callback from a separately compiled library.
        Inst* addr = nullptr;
        for (Inst* i : entry->insts)
            if (i->op == Op::Arg && !i->imm) addr = i;
        if (!addr) addr = ib.make(Op::Arg, ptr_ty);
        for (Block* b : f.blocks)
            if (Inst* r = b->terminator(); r && r->op == Op::Ret) set_operands(r, &addr, &addr + 1);
    }
    for (usize old = result; old < first.size(); ++old) {
        if (!slots[old]) continue;
        NativeArg a = d.args[first[old]];
        for (u32 j = 0; j < a.count; ++j) {
            usize k = first[old] + j;
            words[k] = ib.make(Op::Arg, a.lane_at(j));
            set_imm(words[k], i64(k));
        }
    }
    for (Inst* s : slots)
        if (s) ib.put(s);
    for (usize old = result; old < first.size(); ++old)
        if (slots[old]) native_lanes(ib, d.args[first[old]], slots[old], words.data() + first[old], false);
    if (result)
        for (Block* b : f.blocks) {
            Inst* r = b->terminator();
            if (!r || r->op != Op::Ret) continue;
            Inst* out[4];
            native_lanes(IRBuilder(f).before_terminator(b), d.result, slots[0], out, true);
            set_operands(r, out, out + d.result.count);
        }
}

void native_call(Function& f, Block* b, usize& k, Inst* c) {
    const NativeABI& d = *c->callee->native_abi;
    Inst* dst = d.result.count ? c->ops[0] : nullptr;
    Inst* w[4];
    OpList args;
    for (usize j = dst != nullptr; j < c->ops.size(); ++j) {
        if (args.size() >= d.args.size() || !d.args[args.size()].payload) {
            args.push_back(c->ops[j]);
            continue;
        }
        NativeArg a = d.args[args.size()];
        native_lanes(IRBuilder(f).at(b, k), a, c->ops[j], w, true);
        for (u32 h = 0; h < a.count; ++h) args.push_back(w[h]);
    }
    edit_ops(c, [&](OpList& o) { o = std::move(args); });
    if (!dst) return;
    set_ty(c, d.result.lane);
    usize at = k + 1;
    auto ib = IRBuilder(f).at(b, at);
    w[0] = c;
    for (u32 j = 1; j < d.result.count; ++j) {
        w[j] = ib.make(Op::CallHi, d.result.lane_at(j), {c});
        set_imm(w[j], j);
        f.has_call_hi = true;
    }
    native_lanes(ib, d.result, dst, w, false);
    k = at - 1;
}

} // namespace

void return_in_registers(Module& m, bool calls_listed) {
    // Preserve the front-end's uniform by-address convention through
    // inlining. A platform signature is mandatory even at -O0 and on
    // declarations. Rewrite all calls in the existing parallel walk.
    bool any = !m.native_aggregates.empty();
    if (any)
        for (Function* f : m.native_aggregates) native_definition(*f);
    for (Function* f : m.funcs) {
        if (f->attrs & (FnAttr::Pure | FnAttr::Const)) f->reg_ret = false;
        any |= f->reg_ret;
    }
    if (!any) return;
    for_each_function(m, m.funcs, [&](Function& f) {
        Ty wty[4];
        bool pair[4];
        if (f.reg_ret && !f.blocks.empty()) {
            int n = reg_words(f.ret_pieces, wty, pair, most_ret_words);
            Block* entry = f.blocks[0];
            Inst* slot = f.new_inst(Op::Alloca, ptr_ty);
            slot->imm = 16;
            slot->set_align(max<u32>(f.ret_align, 8));
            usize first = entry->count_leading(Op::Arg);
            entry->insert_at(first, slot);
            for (Inst* i : insts_of(f)) {
                if (i->op == Op::Arg) i->imm == 0 ? kill(i) : set_imm(i, i->imm - 1);
                for (Inst* const& o : i->ops)
                    if (o->op == Op::Arg && o->dead) set_operand(i, usize(&o - i->ops.data()), slot);
            }
            for (Block* b : f.blocks) {
                b->erase_if([](const Inst* i) { return i->op == Op::Arg && i->dead; });
                Inst* r = b->terminator();
                if (!r || r->op != Op::Ret) continue;
                usize at = b->insts.size() - 1;
                Inst* w[4];
                pack_words(IRBuilder(f).at(b, at), f.ret_pieces, w, wty, pair, slot, nullptr, most_ret_words);
                set_operands(r, w, w + n);
            }
            f.params.erase(f.params.begin());
            if (!f.restrict_params.empty()) f.restrict_params.erase(f.restrict_params.begin());
            if (!f.deref_params.empty()) f.deref_params.erase(f.deref_params.begin());
            if (!f.no_capture.empty()) f.no_capture.erase(f.no_capture.begin());
            if (f.dispatch_arg > 0) --f.dispatch_arg;
            f.ret_ty = n ? wty[0] : Ty::None;
            f.sret_size = 0;
        }
        if (calls_listed) {
            check_calls(f);
            if (none_of(f.calls, [](const Inst* c) {
                    const Function* g = c->callee;
                    return g && (g->reg_ret || (g->native_abi && g->native_abi->expand));
                })) return;
        }
        for (Block* b : f.blocks)
            for (usize k = 0; k < b->insts.size(); ++k) {
                Inst* c = b->insts[k];
                if (c->op != Op::Call || !c->callee || c->ops.empty()) continue;
                if (c->callee->native_abi && c->callee->native_abi->expand) {
                    native_call(f, b, k, c);
                    continue;
                }
                if (!c->callee->reg_ret) continue;
                const Function& g = *c->callee;
                int n = reg_words(g.ret_pieces, wty, pair, most_ret_words);
                Inst* p = c->ops[0];
                erase_operand(c, 0);
                set_ty(c, n ? wty[0] : Ty::None);
                usize at = k + 1;
                Inst* w[2] = {c, n == 2 ? IRBuilder(f).at(b, at).make(Op::CallHi, wty[1], {c}) : nullptr};
                f.has_call_hi |= n == 2;
                unpack_words(IRBuilder(f).at(b, at), g.ret_pieces, w, wty, pair, p, most_ret_words);
                k = at - 1;
            }
    });
}

}
