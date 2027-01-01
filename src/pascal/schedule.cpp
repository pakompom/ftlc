// MIT License, see LICENSE
#include "pascal/schedule.h"
#include "pascal/model.h"

namespace Ftl::Pascal {

static Code value(Code slot) { return (*slot)[0]; }
static bool acts(Code slot) { return cpp::acts(value(slot)); }
static bool changes(Code slot) { return cpp::changes(value(slot)); }

bool Symbol::confined() const {
    return (role == Role::Var || role == Role::Result) && !exposed && !absolute && !boxed && !typed_const &&
        !type->custom_lifetime && frame();
}

// Collect the confined variables read by x. Stop at any other source of data.
using Variables = SmallVec<const Symbol*, 4>;
static bool steady(Code x, Variables& used) {
    switch (x->op) {
    case Op::Number: return true;
    case Op::Name:
        if (!x->symbol->confined()) return false;
        used.push_back(x->symbol);
        return true;
    case Op::Text: return cpp::is(x, "ps_self") || cpp::is(x, "nullptr");
    case Op::Place: return steady((*x)[0], used);
    case Op::Field:
        if (x->detail & Node::Pointer) return false;
        break;
    case Op::Method: {
        StringView name(x->text, x->length); // the handle of a string or array, not its elements
        if (name != "raw" && name != "data" && name != "size") return false;
        break;
    }
    case Op::Cast: case Op::Not: case Op::Complement: case Op::Negate: case Op::Binary: case Op::Make: case Op::Enclosed: break;
    default: return false;
    }
    return std::ranges::all_of(*x, [&](Code part) { return steady(part, used); });
}

// Bound repeated searches through the operands of nested calls.
static bool uses(Code x, const Variables& variables, int& budget) {
    if (--budget < 0) return true;
    if (x->op == Op::Name) return std::ranges::find(variables, x->symbol) != variables.end();
    if (x->op == Op::Text || x->op == Op::Routine) {
        StringView text = cpp::leaf(x);
        return std::ranges::any_of(variables, [&](const Symbol* s) { return mentions(text, s->cpp); });
    }
    return std::ranges::any_of(*x, [&](Code part) { return part && uses(part, variables, budget); });
}

// Can reversing these operands change the result or the first exception?
static bool interfere(Code a, Code b) {
    if ((a->slot_flags | b->slot_flags) & SlotFlag::Constant) return false;
    if (acts(a) && acts(b)) return true;
    if (!changes(a)) swap(a, b);
    if (!changes(a)) return false; // raising doesn't change what the other one reads
    Variables variables;
    int budget = 200;
    return !steady(value(b), variables) || (!variables.empty() && uses(value(a), variables, budget));
}

// A field or element can outlive its temporary owner if bound by reference.
static bool lasting(Code x) {
    return x->facts & Fact::Stored || !(x->op == Op::Field || x->op == Op::Index || x->op == Op::Place || x->op == Op::Enclosed);
}

#ifdef FTL_CHECKED
// These helpers return a reference into their operand.
static void check_lasting(Code x) {
    while (x->op == Op::Field || x->op == Op::Index || x->op == Op::Place || x->op == Op::Enclosed) {
        if (x->detail & Node::Pointer && (x->op == Op::Field || x->op == Op::Index)) return;
        x = (*x)[0];
    }
    if (x->op != Op::Call) return;
    StringView name = cpp::leaf((*x)[0]);
    if (name != "ps_checked_at" && name != "ps_checked_write" && !name.starts_with("static_cast")) return;
    if (!((*x)[1]->facts & Fact::Stored)) fatal("{} refers to a temporary", name);
    check_lasting((*x)[1]);
}
#endif

Code Scheduler::bind(Steps& steps, Node::Binding how, StringView prefix, Code value) {
    Code name = cpp::name(String(prefix) + std::to_string(++names));
    steps.push_back(cpp::bind(how, name, value));
    return name;
}

Code Scheduler::save(Steps& steps, Code slot, Code value) {
    bool reference = slot->slot_flags & SlotFlag::Reference && lasting(value);
#ifdef FTL_CHECKED
    if (reference) check_lasting(value);
#endif
    Code name = bind(steps, reference ? Node::Forward : Node::Copy, slot->text, value);
    return slot->slot_flags & SlotFlag::Move ? cpp::compute("std::move", {name}) : name;
}

Code Scheduler::unnamed(Code slot, Code value) const {
    if (slot->slot_flags & SlotFlag::Assigned) value = cpp::assigned(value);
    return slot->slot_flags & SlotFlag::Copied ? cpp::make(slot->type, {value}) : value;
}

Code Scheduler::lower(Code x, bool write) {
    if (!(x->facts & Fact::Pending)) return x;
    switch (x->op) {
    case Op::Slot:
        for (usize i = operands.size(); i; --i)
            if (operands[i - 1].slot == x) return operands[i - 1].value;
        fatal("Pascal operand used outside its evaluation order");
    case Op::Written: return lower((*x)[0], true);
    case Op::Place: return lower((*x)[write], false);
    case Op::CheckPointer: return cpp::checked("ps_nonnull", {lower((*x)[0], false)});
    case Op::Address: return cpp::address(x->detail & Node::Location ? location((*x)[0]) : lower((*x)[0], write));
    case Op::Deref: return cpp::deref(lower((*x)[0], write && (*x)[0]->op == Op::Sequence));
    case Op::Order: return order(x, write);
    case Op::Join: return join(x, nullptr);
    case Op::Append: return join((*x)[1], (*x)[0]);
    default: {
        // Only the last operand of a sequence can be the write target.
        SmallVec<Code, 8> parts;
        for (usize i = 0; i < x->count; ++i)
            parts.push_back(lower((*x)[i], write && x->op == Op::Sequence && i + 1 == x->count));
        return cpp::with(x, parts.data());
    }
    }
}

// @P^.Field only computes an offset. @P^.Next^.Field must still load Next,
// and indexing a dynamic array must load its handle.
Code Scheduler::location(Code x) {
    if (!(x->facts & Fact::NilCheck)) return lower(x, false);
    if (x->op == Op::Order && (x->detail & Node::Location)) return order(x, false, true);
    if (x->op != Op::Deref && x->op != Op::Field && x->op != Op::Index) return lower(x, false);
    Code base = (*x)[0];
    if (base->op == Op::CheckPointer) base = lower((*base)[0], false);
    else if ((x->op == Op::Field && !(x->detail & Node::Pointer)) ||
             (x->op == Op::Index && (x->detail & Node::InlineElements))) base = location(base);
    else return lower(x, false);
    if (x->op == Op::Deref) return cpp::deref(base);
    Code parts[] = {base, x->op == Op::Index ? lower((*x)[1], false) : nullptr};
    return cpp::with(x, parts);
}

Code Scheduler::order(Code x, bool write, bool address) {
    const usize n = x->count - 1, outer = operands.size();
    const bool inline_base = address && (*x)[n]->op == Op::Index && ((*x)[n]->detail & Node::InlineElements);
    Steps list;
    for (usize i = 0; i < n; ++i) {
        Code step = (*x)[i];
        if (step->op != Op::Slot) {
            list.push_back(lower(step, false));
            continue;
        }
        const u32 f = step->slot_flags;
        bool keep = false;
        if (!(f & (SlotFlag::Constant | SlotFlag::Inline))) {
            keep = f & SlotFlag::Always || (f & SlotFlag::Repeated && value(step)->count);
            for (usize j = i + 1; j < n && !keep; ++j)
                keep = (*x)[j]->op != Op::Slot || interfere(step, (*x)[j]);
        }
        Code done = inline_base && (f & SlotFlag::Accessed) ? location(value(step))
                                                            : lower(value(step), write && f & SlotFlag::Accessed);
        operands.push_back({step, keep ? save(list, step, done) : unnamed(step, done)});
    }
    Code result = address ? location((*x)[n]) : lower((*x)[n], write);
    operands.resize(outer);
    if (list.empty()) return result;
    if (x->detail & Node::Location) return cpp::deref(cpp::sequence(list, cpp::address(result), lambda));
    return cpp::sequence(list, result, lambda);
}

// Flatten joins of the same width so the runtime allocates only once.
Code Scheduler::join(Code x, Code place) {
    const bool wide = x->detail & Node::Wide;
    auto joins = [&](Code slot) { return value(slot)->op == Op::Join && bool(value(slot)->detail & Node::Wide) == wide; };
    auto separate = [&](Code slot) { return !joins(slot) || value(slot)->detail & Node::Nested; };
    const Code left = (*x)[0], right = (*x)[1];
    Steps list;
    Vec<Code> items;
    bool append = place != nullptr;
    Code prefix = nullptr;
    if (separate(left) && separate(right) && left->slot_flags & SlotFlag::Late && interfere(left, right)) {
        Code second = bind(list, Node::Copy, "p", lower(value(right), false));
        items = {lower(value(left), false), second};
        if (joins(left)) append = false;
    } else {
        struct Part { Code slot; bool save; };
        SmallVec<Part, 4> parts;
        SmallVec<Code, 8> todo{right, left};
        while (!todo.empty()) {
            Code slot = take_back(todo);
            if (joins(slot)) {
                todo.push_back((*value(slot))[1]);
                todo.push_back((*value(slot))[0]);
            } else parts.push_back({slot, false});
        }

        // A suffix can redirect P^ or raise before a destination check.
        // Finish it before locating the target of an indirect assignment.
        const bool indirect = place && place->op != Op::Name;
        // PsPart borrows a character buffer. Save a stored string before a
        // later call can change it. If we move a call out of the list, also
        // preserve earlier reads such as a character converted to a string.
        SmallVec<Code, 4> writes;
        bool saved = false;
        for (usize i = parts.size(); i--;) {
            Part& part = parts[i];
            Code slot = part.slot;
            if (slot->slot_flags & SlotFlag::Constant) continue;
            part.save = (saved || (indirect && i != 0)) && acts(slot);
            if (!part.save && (saved || (slot->facts & Fact::Stored)))
                part.save = std::ranges::any_of(writes, [&](Code later) { return interfere(slot, later); });
            saved |= part.save;
            if (changes(slot)) writes.push_back(slot);
        }
        items.reserve(parts.size());
        for (const Part& part : parts) {
            Code text = lower(value(part.slot), false);
            items.push_back(part.save ? bind(list, Node::Copy, "p", text) : text);
        }
        if (parts.front().save) prefix = items.front();
    }
    Code args = cpp::list(items);
    if (place) place = lower(place, true);
    Code sum;
    if (append) {
        auto assign = [&](cpp::Fragment fn) {
            return prefix ? cpp::call(fn, {place, args, prefix}) : cpp::call(fn, {place, args});
        };
        sum = wide ? assign("ps_assign_concat<char16_t>") : assign("ps_assign_concat<char>");
    } else {
        sum = wide ? cpp::compute("ps_concat<char16_t>", {args}) : cpp::compute("ps_concat<char>", {args});
        if (place) sum = cpp::splice(Level::Assign, {place, "=", sum});
    }
    return cpp::sequence(list, sum, lambda);
}

} // namespace Ftl::Pascal
