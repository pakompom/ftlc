// MIT License, see LICENSE
#include "pascal/body.h"

namespace Ftl::Pascal {

// Unlike ordinary calls, intrinsics have no formal parameter list to tell
// the binder which actuals denote destinations. Unknown by-reference
// effects (including a partial byte copy) can initialize the storage.
void Parser::intrinsic_access(const String& name, const Vec<Expr>& args) {
    for (usize i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        if (!arg.use) continue;
        if (((name == "read" || name == "readln") && (i || arg.type->cpp != "PsFile")) ||
            ((name == "assign" || name == "assignfile") && i == 0) || (name == "val" && i > 0) ||
            (name == "str" && i == 1) || (name == "getmem" && i == 0 && args.size() == 2) ||
            (name == "new" && i == 0) || ((name == "blockread" || name == "blockwrite") && i == 3))
            access(arg, Access::Write);
        else if ((i == 0 && (name == "inc" || name == "dec" || name == "interlockedincrement" ||
                 name == "interlockeddecrement" || name == "interlockedcompareexchange")))
            access(arg, Access::Update);
        else if ((i == 0 && (name == "fillchar" || name == "fillbyte" || name == "fillword" ||
                             name == "filldword" || name == "fillqword")) ||
                 (i == 1 && (name == "move" || name == "blockread")))
            access(arg, Access::Address);
    }
}

} // namespace Ftl::Pascal

namespace Ftl::Pascal::body {

namespace {

struct Control {
    Routine* proc;
    UnorderedMap<Symbol*, Statement*> labels;
    Vec<Statement*> jumps;
    unsigned protected_id = 0;

    static const Statement* region(const Statement* s) {
        while (s->parent) {
            if (s->parent->protected_block()) return s;
            s = s->parent;
        }
        return nullptr;
    }

    static bool contains(const Statement* block, const Statement* s) {
        for (; s; s = s->parent) if (s == block) return true;
        return false;
    }

    // Whether a statement follows a declaration in the same block.
    static bool declared_before(const Statement& declaration, const Statement* s) {
        for (; s->parent; s = s->parent)
            if (s->parent == declaration.parent) return &declaration < s;
        return false;
    }

    void resolve_gotos() {
        for (auto* s : jumps) {
            auto pos = labels.find(s->symbol);
            if (pos == labels.end()) error(*s->at, "undefined label '" + s->symbol->name + "'");
            Statement* dest = s->target = pos->second;
            if (region(s) != region(dest))
                error(*s->at, "goto crosses an exception block boundary", dest->at, "label defined here");
            // Entry would skip the construction of the loop state, with
            // receiver or case selector. Exiting these scopes is permitted.
            for (auto* outer = dest->parent; outer; outer = outer->parent) {
                if (outer->op != Op::Counted && outer->op != Op::Elements && outer->op != Op::Enumerator &&
                    outer->op != Op::With && outer->op != Op::Case) continue;
                if (contains(outer, s)) break;
                error(*s->at, "unsupported goto into a '" + outer->at->text() + "' statement",
                      dest->at, "label '" + dest->at->spelling() + "' is inside this statement");
            }
            // The same holds for an inline variable in front of the label.
            for (const Statement* inner = dest; inner->parent; inner = inner->parent)
                for (const auto& before : inner->parent->parts) {
                    if (&before == inner) break;
                    if (before.op != Op::Declare || declared_before(before, s)) continue;
                    error(*s->at, "goto skips the declaration of '" + before.at->spelling() + "'",
                          before.at, "declared here");
                }
        }
    }

    void transfer(Statement& s) {
        // Only a transfer leaving a protected body goes through its
        // cleanup. An inner loop still owns its own Break and Continue.
        for (auto* child = &s; child->parent; child = child->parent) {
            auto& outer = *child->parent;
            if (outer.loop() && s.op != Op::Exit) {
                s.target = &outer;
                return;
            }
            if (!outer.protected_block()) continue;
            if (child == &outer.parts[0]) outer.transfers |= transfer_bit(s.op);
            else if (outer.op == Op::Finally) error(*s.at, "cannot jump out of a finally block");
        }
        if (s.op != Op::Exit) error(*s.at, "Break and Continue require a loop");
    }

    void visit(Statement& s, Statement* parent = nullptr) {
        s.parent = parent;
        switch (s.op) {
        case Op::Label:
            if (!labels.emplace(s.symbol, &s).second)
                error(*s.at, "duplicate label '" + s.at->text() + "'", labels.at(s.symbol)->at, "first definition here");
            break;
        case Op::Goto: jumps.push_back(&s); break;
        case Op::Break: case Op::Continue: case Op::Exit: transfer(s); break;
        case Op::Finally: case Op::Except: s.temp = "ps_flow" + std::to_string(++protected_id); break;
        case Op::Raise:
            if (proc && proc->no_return && !region(&s))
                error(*s.at, "unprotected raise is not allowed in a noreturn routine");
            break;
        case Op::Reraise: {
            bool handled = false;
            for (auto* r = region(&s); r; r = region(r->parent))
                if (r->parent->op == Op::Except && r != &r->parent->parts[0]) handled = true;
            if (!handled) error(*s.at, "bare raise requires an exception handler");
            break;
        }
        default: break;
        }
        for (auto& part : s.parts) visit(part, &s);
    }
};

// Track possible assignments. A warning means no reachable predecessor
// supplies a value, including at a join reached via a backwards goto.
// Taking an address is a possible write. Escaping aliases and captured
// storage are left out where a local graph cannot see the writer.
struct Initialization {
    static constexpr u32 none = UINT32_MAX;
    struct Targets {
        u32 leave = 0, stop = none, again = none, handler = none;
    };
    struct Edge {
        u32 to;
        u32 when = none;
    };
    struct Block {
        const Statement* statement = nullptr;
        SmallVec<Edge, 2> next;
        u32 resume = none;
        u64 assigned = 0, in = 0;
        bool reached = false, queued = false;
    };
    Vec<Block> blocks;
    UnorderedMap<const Statement*, u32> labels;
    Vec<u32> pending;
    Vec<Symbol*> locals;
    UnorderedMap<Symbol*, u32> index;
    Symbol* result = nullptr;

    u32 block(const Statement* s = nullptr) {
        u32 i = blocks.size();
        blocks.emplace_back().statement = s;
        return i;
    }

    void edge(u32 i, u32 to, u32 when = none) {
        if (to != none) blocks[i].next.push_back({to, when});
    }

    u32 build(const Statement& s, u32 next, Targets target) {
        if (s.op == Op::Block || s.op == Op::List || s.op == Op::Handler || s.op == Op::Arm) {
            for (usize n = s.parts.size(); n; --n)
                next = build(s.parts[n - 1], next, target);
            return next;
        }
        u32 i = block(&s);
        auto branch = [&](u32 yes, u32 no) {
            auto& cond = s.args[0];
            if (!cond.constant || cond.value) edge(i, yes);
            if (!cond.constant || !cond.value) edge(i, no);
        };
        switch (s.op) {
        case Op::Label:
            labels[&s] = i;
            edge(i, build(s.parts[0], next, target));
            break;
        case Op::Goto: pending.push_back(i); break;
        case Op::Exit: edge(i, target.leave); break;
        case Op::Break: edge(i, target.stop); break;
        case Op::Continue: edge(i, target.again); break;
        case Op::Raise: case Op::Reraise: edge(i, target.handler); break;
        case Op::If: {
            u32 yes = build(s.parts[0], next, target);
            u32 no = s.parts.size() == 1 ? next : build(s.parts[1], next, target);
            branch(yes, no);
            break;
        }
        case Op::While: case Op::Repeat: {
            target.stop = next;
            target.again = i;
            u32 body = build(s.parts[0], i, target);
            if (s.op == Op::While) branch(body, next);
            else {
                branch(next, body);
                return body;
            }
            break;
        }
        case Op::Counted: case Op::Elements: case Op::Enumerator: {
            // Neither bound nor the enumerable is evaluated on a back edge.
            target.stop = next;
            target.again = block();
            edge(i, target.again);
            edge(target.again, next);
            edge(target.again, build(s.parts[0], target.again, target));
            break;
        }
        case Op::With: edge(i, build(s.parts[0], next, target)); break;
        case Op::Case:
            for (auto& arm : s.parts) edge(i, build(arm, next, target));
            if (!s.exhaustive) edge(i, next);
            break;
        case Op::Except: {
            u32 dispatch = block();
            for (usize j = 1; j < s.parts.size(); ++j) edge(dispatch, build(s.parts[j], next, target));
            if (s.parts.back().match) edge(dispatch, target.handler);
            target.handler = dispatch;
            edge(i, build(s.parts[0], next, target));
            break;
        }
        case Op::Finally: {
            // Share the cleanup graph, including nested finally blocks.
            // Only activate a continuation when its entry was reached.
            // In particular, rethrowing must not create a normal return.
            u32 resume = block();
            u32 clean = build(s.parts[1], resume, target);
            auto route = [&](u32 destination) {
                if (destination == none) return clean;
                u32 entry = block();
                blocks[entry].resume = resume;
                edge(entry, clean);
                edge(resume, destination, entry);
                return entry;
            };
            if (s.transfers & transfer_bit(Op::Exit)) target.leave = route(target.leave);
            if (s.transfers & transfer_bit(Op::Break)) target.stop = route(target.stop);
            if (s.transfers & transfer_bit(Op::Continue)) target.again = route(target.again);
            target.handler = route(target.handler);
            edge(i, build(s.parts[0], route(next), target));
            break;
        }
        default:
            if (s.op != Op::Call || !s.args[0].terminates) edge(i, next);
            break;
        }
        if (target.handler != none && !s.protected_block() &&
            (s.op == Op::Call || s.store || any_of(s.args, [](const Expr& e) { return e.effect; })))
            edge(i, target.handler);
        return i;
    }

    void solve(u32 entry, u32 first) {
        auto bit = [&](Symbol* sym) -> u64 {
            auto it = index.find(sym);
            if (it == index.end() || it->second - first >= 64) return 0;
            return u64{1} << (it->second - first);
        };
        for (auto& b : blocks) {
            b.in = b.assigned = 0;
            b.reached = false;
            if (auto* s = b.statement) {
                for (auto& use : s->uses)
                    if (use.mode == Access::Write || use.mode == Access::Update || use.mode == Access::Address)
                        b.assigned |= bit(use.symbol);
                if (s->op == Op::Exit && s->store) b.assigned |= bit(result);
            }
        }
        Vec<u32> work{entry};
        blocks[entry].reached = blocks[entry].queued = true;
        auto enqueue = [&](u32 i) {
            if (!blocks[i].queued) work.push_back(i);
            blocks[i].queued = true;
        };
        while (!work.empty()) {
            auto& from = blocks[take_back(work)];
            from.queued = false;
            u64 out = from.in | from.assigned;
            for (auto dest : from.next) {
                if (dest.when != none && !blocks[dest.when].reached) continue;
                auto& to = blocks[dest.to];
                if (to.reached && !(out & ~to.in)) continue;
                if (!to.reached && to.resume != none && blocks[to.resume].reached) enqueue(to.resume);
                to.in |= out;
                to.reached = true;
                enqueue(dest.to);
            }
        }
        u64 warned = 0;
        // Blocks need not be numbered in source order. The tokens of one
        // routine, including any included source, form a single sequence.
        At first_read[64]{};
        if (warn_on(Warn::Uninitialized)) for (auto& b : blocks) {
            if (!b.reached || !b.statement) continue;
            u64 available = b.in;
            for (auto& use : b.statement->uses) {
                if (use.mode == Access::Unevaluated) continue;
                u64 mask = bit(use.symbol);
                if (!mask || (mask & available)) continue;
                if (use.mode == Access::Read || use.mode == Access::Update) {
                    At& location = first_read[std::countr_zero(mask)];
                    if (!location || use.at < location) location = use.at;
                    warned |= mask;
                }
                if (use.mode != Access::Read) available |= mask;
            }
        }
        for (u64 bits = warned; bits; bits &= bits - 1) {
            unsigned n = std::countr_zero(bits);
            auto* sym = locals[first + n];
            String name = sym == result ? "function result" :
                "local variable '" + sym->at->spelling() + "'";
            warn_at(Warn::Uninitialized, *first_read[n], name + " is read before assignment");
        }
        auto& end = blocks[0];
        if (end.reached && (bit(result) & ~(end.in | warned)))
            warn_at(Warn::ReturnType, *result->at, "function '" + result->at->spelling() + "' returns without setting its result");
    }

    void run(const Statement& root, Routine* proc) {
        if (!proc || proc->main || !proc->at->file || proc->at->file->starts_with('<')) return;
        bool reads = warn_on(Warn::Uninitialized);
        if (!reads && !warn_on(Warn::ReturnType)) return;
        auto add = [&](Symbol* sym) {
            if (!sym || !sym->init.empty() || sym->absolute) return;
            Type* t = sym->type;
            if (!t->ordinal() && !t->real() && !t->pointer() && t->kind != Kind::Proc) return;
            if (contains(proc->captures, sym)) return;
            index[sym] = locals.size();
            locals.push_back(sym);
        };
        if (reads) for (auto* v : proc->scope->vars)
            if (v->role == Role::Var && v->referenced) add(v);
        result = proc->scope->local("result");
        if (result && result->role == Role::Result && !proc->no_return) add(result);
        else result = nullptr;
        if (locals.empty()) return;
        for (auto* v : proc->scope->vars) if (v->absolute) index.erase(v->absolute_target);
        block(); // ordinary return
        u32 entry = build(root, 0, {});
        for (auto i : pending) edge(i, labels.at(blocks[i].statement->target));
        for (u32 first = 0; first < locals.size(); first += 64) solve(entry, first);
    }
};

// A scalar inline whose alternatives both assign the result has a saved
// result slot in the caller's Delphi argument preparation. Inspect the
// actual branches rather than just counting writes in the routine.
static const Statement* single(const Statement& stmt) {
    auto* s = &stmt;
    while ((s->op == Op::Block || s->op == Op::List) && s->parts.size() == 1) s = &s->parts[0];
    return s;
}

static bool writes_result(const Statement* s, Symbol* result) {
    return s->op == Op::Store && s->store->place.sym == result;
}

static bool selector(const Statement& root, Symbol* result) {
    const auto* s = single(root);
    if (writes_result(s, result)) return s->store->value.demand.selector;
    return s->op == Op::If && s->parts.size() == 2 &&
        writes_result(single(s->parts[0]), result) && writes_result(single(s->parts[1]), result);
}

} // namespace

bool accessor(const Statement& root, Routine* proc) {
    if (!proc->accessor_candidate() || !proc->at->mode.inlining || !proc->children.empty()) return false;
    // The library does not change between builds, so copying its small
    // routines never costs a rebuild.
    if (proc->scope->module && proc->scope->module->builtin) return proc->body.end - proc->body.begin <= 48;
    // Accessors have no local state or parameter cleanup. Parameters only
    // select storage; general arithmetic wrappers keep their unit boundary.
    for (auto* v : proc->scope->vars)
        if (v->role != Role::Result && v->name != "self" &&
            !std::ranges::any_of(proc->params, [&](const Param& p) { return p.name == v->name; })) return false;
    const auto* s = single(root);
    if ((s->op != Op::Store && s->op != Op::Exit) || !s->store ||
        s->store->place.sym != proc->scope->local("result")) return false;
    const auto& value = s->store->value;
    return !value.effect && !value.is_constant() && value.scalar_cost() <= 6 &&
        (proc->params.empty() || value.accessor_projection);
}

void analyze(Statement& root, Routine* proc) {
    Control control{proc};
    control.visit(root);
    control.resolve_gotos();
    Initialization{}.run(root, proc);
    if (proc && proc->saves_selector())
        proc->saved_selector = selector(root, proc->scope->local("result"));
}

} // namespace Ftl::Pascal::body
