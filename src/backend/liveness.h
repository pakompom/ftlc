// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "ir/ir.h"

namespace Ftl::Backend {

using namespace IR;

inline bool defines_value(const Inst* i) { return i->ty != Ty::None && i->op != Op::Store && !is_terminator(i->op); }

struct LivenessSets {
    struct Word {
        u64 in, out;
        u32 base;
    };
    Vec<SmallVec<Word, 1>> rows;
    Vec<i32> idx, val;

    template <class F>
    void each(usize b, bool out, F&& fn) const {
        if (rows.empty()) return;
        for (const Word& w : rows[b])
            for (u64 m = out ? w.out : w.in; m; m &= m - 1) fn(val[w.base + __builtin_ctzll(m)]);
    }
    template <class F> void each_in(usize b, F&& fn) const { each(b, false, fn); }
    template <class F> void each_out(usize b, F&& fn) const { each(b, true, fn); }

    [[nodiscard]] bool live_in_at(i32 v, const Block* b) const {
        if (rows.empty()) return false;
        i32 g = idx[v];
        if (g < 0) return false;
        const auto& row = rows[b->id];
        u32 base = u32(g) & ~63u;
        auto it = std::lower_bound(row.begin(), row.end(), base, [](const Word& w, u32 x) { return w.base < x; });
        return it != row.end() && it->base == base && ((it->in >> (g & 63)) & 1);
    }
};

template <class Skip, class ForEachUse>
[[gnu::always_inline]] inline void cross_block_uses(const Function& f, Skip&& skip, ForEachUse&& for_each_use,
                                                    Vec<Pair<u32, i32>>& uses, Vec<Pair<u32, i32>>& phi_uses) {
    Vec<u32> def_stamp(usize(f.next_id), 0);
    for (Block* b : f.blocks) {
        u32 stamp = u32(b->id) + 1;
        for (Inst* i : b->insts) {
            if (i->op == Op::Phi) {
                def_stamp[i->id] = stamp;
                for (usize k = 0; k < i->ops.size(); ++k)
                    if (!skip(i->ops[k]->id)) phi_uses.push_back({u32(b->preds[k]->id), i->ops[k]->id});
                continue;
            }
            if (skip(i->id)) continue;
            for_each_use(i, [&](Inst* o) {
                if (def_stamp[o->id] != stamp) uses.push_back({u32(b->id), o->id});
            });
            if (defines_value(i)) def_stamp[i->id] = stamp;
        }
    }
}

inline void propagate_liveness(const Function& f, usize words, const Vec<u64>& def, Vec<u64>& live_in, Vec<u64>& live_out) {
    usize nb = f.blocks.size();
    Vec<u32> work(nb);
    for (usize bi = 0; bi < nb; ++bi) work[bi] = u32(bi);
    Vec<u8> queued(nb, 1);
    while (!work.empty()) {
        usize bi = take_back(work);
        queued[bi] = 0;
        Block* b = f.blocks[bi];
        u64* out = live_out.data() + bi * words;
        for (Block* x : b->succs) {
            const u64* in = live_in.data() + x->id * words;
            for (usize w = 0; w < words; ++w) out[w] |= in[w];
        }
        u64* in = live_in.data() + bi * words;
        bool grew = false;
        for (usize w = 0; w < words; ++w) {
            u64 nv = in[w] | (out[w] & ~def[bi * words + w]);
            if (nv != in[w]) {
                in[w] = nv;
                grew = true;
            }
        }
        if (grew)
            for (Block* p : b->preds)
                if (!queued[p->id]) {
                    queued[p->id] = 1;
                    work.push_back(u32(p->id));
                }
    }
}

template <class Defines>
[[gnu::always_inline]] inline void solve_liveness(const Function& f, const Vec<Pair<u32, i32>>& uses,
                                                 const Vec<Pair<u32, i32>>& phi_uses, const Vec<Inst*>* used,
                                                 Defines&& defines, LivenessSets& s) {
    usize n = usize(f.next_id), nb = f.blocks.size();
    s.rows.clear(), s.val.clear();
    if (uses.empty() && phi_uses.empty()) return;
    s.idx.assign(n, -1);
    auto mark = [&](i32 v) {
        if (s.idx[v] < 0) s.idx[v] = 0, s.val.push_back(v);
    };
    for (auto& [blk, v] : uses) mark(v);
    for (auto& [blk, v] : phi_uses) mark(v);
    sort(s.val);
    for (usize k = 0; k < s.val.size(); ++k) s.idx[s.val[k]] = i32(k);

    Vec<i32> def_block(s.val.size(), -1);
    if (used) {
        for (const Inst* i : *used)
            if (defines(i)) def_block[s.idx[i->id]] = i->block->id;
    } else {
        for (Block* b : f.blocks)
            for (Inst* i : b->insts)
                if (s.idx[i->id] >= 0 && defines(i)) def_block[s.idx[i->id]] = b->id;
    }

    // Values propagate independently. Solve up to 1024 at a time (384 bytes
    // per block across the three tables) and keep only nonempty words.
    usize total = (s.val.size() + 63) / 64;
    constexpr usize batch = 1024 / 64;
    s.rows.resize(nb);
    Vec<u64> live_in, live_out, def;
    for (usize start = 0; start < total; start += batch) {
        usize words = min(total - start, batch);
        live_in.assign(nb * words, 0), live_out.assign(nb * words, 0);
        def.assign(nb * words, 0);
        auto bit = [&](Vec<u64>& v, usize blk, usize g) {
            usize w = g / 64 - start;
            if (w < words) v[blk * words + w] |= 1ull << (g & 63);
        };
        // Every block sees all uses before propagation starts. Subsequent
        // visits only add bits to these initial live-in and live-out sets.
        for (auto& [blk, v] : uses) bit(live_in, blk, s.idx[v]);
        for (auto& [blk, v] : phi_uses) bit(live_out, blk, s.idx[v]);
        for (usize g = start * 64; g < min((start + words) * 64, def_block.size()); ++g)
            if (def_block[g] >= 0) bit(def, def_block[g], g);
        propagate_liveness(f, words, def, live_in, live_out);
        for (usize b = 0; b < nb; ++b)
            for (usize w = 0; w < words; ++w) {
                u64 in = live_in[b * words + w], out = live_out[b * words + w];
                if (in | out) s.rows[b].push_back({in, out, u32((start + w) * 64)});
            }
    }
}

}
