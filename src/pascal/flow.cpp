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

void analyze(Statement& root, Routine* proc) {
    Control control{proc};
    control.visit(root);
    control.resolve_gotos();
    if (proc && proc->inline_hint && !proc->no_inline && !proc->owner &&
        (proc->result->ordinal() || proc->result->real()))
        proc->saved_selector = selector(root, proc->scope->local("result"));
}

} // namespace Ftl::Pascal::body
