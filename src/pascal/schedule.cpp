// MIT License, see LICENSE
#include "pascal/schedule.h"
#include "pascal/model.h"

namespace Ftl::Pascal {

static bool is_leaf(Code x) { return !x->count; }
static u32 flags(Code slot) { return slot->length; }
static Code value(Code slot) { return (*slot)[0]; }
static bool acts(Code slot) { return cpp::acts(value(slot)); }
static bool changes(Code slot) { return cpp::changes(value(slot)); }

bool Symbol::confined() const {
    return (role == Role::Var || role == Role::Result) && !exposed && !absolute && !boxed && !typed_const &&
        !type->custom_lifetime && frame();
}

// Whether a value depends only on confined variables, which are added to a list.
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

// Limited, since nested calls would search the same operands repeatedly.
static bool uses(Code x, const Variables& variables, int& budget) {
    if (--budget < 0) return true;
    if (x->op == Op::Name) return std::ranges::find(variables, x->symbol) != variables.end();
    if (x->op == Op::Text || x->op == Op::Routine) {
        StringView text = cpp::leaf(x);
        return std::ranges::any_of(variables, [&](const Symbol* s) { return mentions(text, s->cpp); });
    }
    return std::ranges::any_of(*x, [&](Code part) { return part && uses(part, variables, budget); });
}

// Whether evaluating two operands in the opposite order could be noticed.
static bool interfere(Code a, Code b) {
    if ((flags(a) | flags(b)) & SlotFlag::Constant) return false;
    if (acts(a) && acts(b)) return true;
    if (!changes(a)) swap(a, b);
    if (!changes(a)) return false; // raising doesn't change what the other one reads
    Variables variables;
    int budget = 200;
    return !steady(value(b), variables) || uses(value(a), variables, budget);
}

// A reference to a temporary only extends its lifetime if it names all of it.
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
    bool reference = flags(slot) & SlotFlag::Reference && lasting(value);
#ifdef FTL_CHECKED
    if (reference) check_lasting(value);
#endif
    Code name = bind(steps, reference ? Node::Forward : Node::Copy, slot->text, value);
    return flags(slot) & SlotFlag::Move ? cpp::call("std::move", {name}) : name;
}

Code Scheduler::unnamed(Code slot, Code value) const {
    if (flags(slot) & SlotFlag::Assigned) value = cpp::assigned(value);
    return flags(slot) & SlotFlag::Copied ? cpp::make(slot->type, {value}) : value;
}

Code Scheduler::lower(Code x, bool write) {
    switch (x->op) {
    case Op::Slot:
        for (usize i = operands.size(); i; --i)
            if (operands[i - 1].first == x) return operands[i - 1].second;
        fatal("a Pascal operand is used outside of its evaluation order");
    case Op::Written: return lower((*x)[0], true);
    case Op::Place: return lower((*x)[write], false);
    case Op::Address: {
        Code place = lower((*x)[0], write);
        return place == (*x)[0] ? x : cpp::address(place);
    }
    case Op::Deref: {
        // Other operands only yield the pointer.
        Code pointer = lower((*x)[0], write && (*x)[0]->op == Op::Sequence);
        return pointer == (*x)[0] ? x : cpp::deref(pointer);
    }
    case Op::Order: return order(x, write);
    case Op::Join: return join(x, nullptr);
    case Op::Append: return join((*x)[1], (*x)[0]);
    case Op::Sequence: {
        // Named by the binder. Its value is used after the sequence ends.
        Steps list;
        for (usize i = 0; i + 1 < x->count; ++i) list.push_back(lower((*x)[i], false));
        return cpp::sequence(list, lower((*x)[x->count - 1], write), x->detail & Node::Lambda);
    }
    default: return rebuild(x);
    }
}

Code Scheduler::rebuild(Code x) {
    SmallVec<Code, 8> parts;
    bool changed = false;
    for (Code part : *x) {
        parts.push_back(lower(part, false));
        changed |= parts.back() != part;
    }
    return changed ? cpp::with(x, parts.data()) : x;
}

Code Scheduler::order(Code x, bool write) {
    const usize n = x->count - 1, outer = operands.size();
    Steps list;
    for (usize i = 0; i < n; ++i) {
        Code step = (*x)[i];
        if (step->op != Op::Slot) {
            list.push_back(lower(step, false));
            continue;
        }
        const u32 f = flags(step);
        bool keep = false;
        if (!(f & (SlotFlag::Constant | SlotFlag::Inline))) {
            keep = f & SlotFlag::Always || (f & SlotFlag::Repeated && !is_leaf(value(step)));
            for (usize j = i + 1; j < n && !keep; ++j)
                keep = (*x)[j]->op == Op::Slot ? interfere(step, (*x)[j]) : !(f & SlotFlag::Constant);
        }
        Code done = lower(value(step), write && f & SlotFlag::Accessed);
        operands.push_back({step, keep ? save(list, step, done) : unnamed(step, done)});
    }
    Code result = lower((*x)[n], write);
    operands.resize(outer);
    if (list.empty()) return result;
    if (x->detail & Node::Location) return cpp::deref(cpp::sequence(list, cpp::address(result), lambda));
    return cpp::sequence(list, result, lambda);
}

// Allocate once per concatenation. Operands are read from left to right.
// Given a place, it holds the first part and receives the result.
Code Scheduler::join(Code x, Code place) {
    const bool wide = x->detail & Node::Wide;
    auto joins = [&](Code slot) { return value(slot)->op == Op::Join && bool(value(slot)->detail & Node::Wide) == wide; };
    auto separate = [&](Code slot) { return !joins(slot) || value(slot)->detail & Node::Nested; };
    Vec<Part> parts;
    Steps list;
    const Code left = (*x)[0], right = (*x)[1];
    if (separate(left) && separate(right) && flags(left) & SlotFlag::Late && interfere(left, right)) {
        Code second = bind(list, Node::Copy, "p", lower(value(right), false));
        parts = {{left, lower(value(left), false), joins(left)}, {right, second, true}};
    } else {
        auto flatten = [&](auto& flatten, Code join) -> void {
            // Repeated additions nest on the left.
            Vec<Code> rest{(*join)[1]};
            while (joins((*join)[0])) {
                join = value((*join)[0]);
                rest.push_back((*join)[1]);
            }
            parts.push_back({(*join)[0], nullptr, false});
            for (usize i = rest.size(); i; --i)
                if (joins(rest[i - 1])) flatten(flatten, value(rest[i - 1]));
                else parts.push_back({rest[i - 1], nullptr, false});
        };
        flatten(flatten, x);
        // The runtime keeps a pointer to each operand's characters while the
        // list is evaluated. A string of its own can't change before it is used.
        auto overtaken = [&](const Part& first, const Part& later) {
            if (!(first.slot->facts & Fact::Stored) || !changes(later.slot)) return false;
            return acts(first.slot) ? !((flags(first.slot) | flags(later.slot)) & SlotFlag::Constant) : interfere(first.slot, later.slot);
        };
        usize saved = 0; // calls before this have to run first
        for (usize i = 0; i < parts.size(); ++i) {
            parts[i].save = std::any_of(parts.begin() + i + 1, parts.end(), [&](const Part& p) { return overtaken(parts[i], p); });
            if (parts[i].save) saved = i;
        }
        for (usize i = 0; i < parts.size(); ++i) {
            Part& p = parts[i];
            p.save |= i < saved && acts(p.slot);
            p.name = lower(value(p.slot), false);
            if (p.save) p.name = bind(list, Node::Copy, "p", p.name);
        }
    }
    Vec<Code> items;
    for (const Part& p : parts) items.push_back(p.name);
    Vec<Code> args{cpp::list(items)};
    if (place) place = lower(place, true);
    if (place && !parts[0].save) args.insert(args.begin(), place);
    Code sum = parts[0].save || !place ? (wide ? cpp::call("ps_concat<char16_t>", args) : cpp::call("ps_concat<char>", args))
                                      : (wide ? cpp::call("ps_assign_concat<char16_t>", args) : cpp::call("ps_assign_concat<char>", args));
    if (place && parts[0].save) sum = cpp::splice(Level::Assign, {place, "=", sum});
    return cpp::sequence(list, sum, lambda);
}

} // namespace Ftl::Pascal
