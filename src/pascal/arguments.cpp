// MIT License, see LICENSE
#include "pascal/arguments.h"

namespace Ftl::Pascal::calls {

Demand Actual::bound_demand() const {
    if (form == Slice) return operand.rest->items[1].demand;
    if (!split_bound()) return {};
    Demand bound = operand.demand;
    bound.score |= 0x1c47;
    return bound;
}

Code Actual::bound_value() const {
    return form == Slice ? operand.rest->items[1].code : cpp::query(operand.code, "size");
}

bool overwritten(const Vec<Actual>& args, usize index) {
    const Actual& text = args[index];
    if (text.pass != Pass::Const || text.form != Actual::Value || !text.operand.lvalue ||
        (text.formal->kind != Kind::String && text.formal->kind != Kind::Dynamic)) return false;
    // Unknown reference targets may alias any compatible variable.
    auto variable = [](const Expr& e) -> const Symbol* {
        const Symbol* s = e.sym;
        if (!s || s->role != Role::Var || s->absolute) return nullptr;
        if (Routine* r = s->frame())
            for (const Param& p : r->params)
                if (p.name == s->name && p.pass != Pass::Value) return nullptr;
        return s;
    };
    const Symbol* source = variable(text.operand);
    for (const Actual& x : args) {
        if (!x.writable()) continue;
        const Symbol* target = variable(x.operand);
        if (source && target) {
            if (source == target) return true;
            continue;
        }
        // Distinct Pascal types can share a handle. A Pointer hard cast
        // can also expose that slot on either side of the call.
        if (x.formal->kind == Kind::Untyped || x.formal->cpp == text.formal->cpp) return true;
        if (x.formal->kind == Kind::Pointer &&
            ((x.operand.code->facts & Fact::Split) || cpp::dereferenced(text.operand.code))) return true;
    }
    return false;
}

Vec<Step> schedule(const Vec<Actual>& args, const Vec<Argument>& demands, const Expr& callee,
                   unsigned reserved, bool receiver, bool indirect, bool delphi, bool cdecl) {
    Vec<Step> steps;
    Vec<Argument> slots;
    auto add = [&](Step step, Argument arg) {
        steps.push_back(step);
        if (delphi) slots.push_back(arg);
    };
    if (receiver) add({Step::Receiver}, {callee.demand});
    for (usize i = 0; i < args.size(); ++i) {
        add({Step::Operand, i}, demands[i]);
        if (!delphi || !args[i].open()) continue;
        // Even constant bounds take an argument slot. A resize can occur
        // between reads of a dynamic array's address and bound.
        add({Step::Bound, i}, {args[i].bound_demand()});
    }
    if (!delphi) return steps;
    if (indirect) add({Step::Target}, {callee.demand, true, false, true});
    auto order = argument_order(slots, reserved - unsigned(receiver), cdecl);
    Vec<Step> result;
    result.reserve(order.size());
    for (usize index : order) result.push_back(steps[index]);
    return result;
}

Code Actual::lower(Parser& p, Steps* steps, u32 flags, Code length) const {
    const Expr& e = operand;
    auto slot = [&](const Expr& value, Code code, u32 more = 0, const char* name = "p") {
        if (!steps) return code;
        steps->push_back(p.operand(value, code, flags | more, name));
        return steps->back();
    };
    auto target = [&] { return slot(e, writable() ? e.target() : e.code, SlotFlag::Reference); };
    switch (form) {
    case Value: {
        bool ref = pass == Pass::ConstRef || (pass == Pass::Const &&
            (formal->kind == Kind::Record || formal->kind == Kind::Array || formal->kind == Kind::ShortString ||
             formal->kind == Kind::Variant));
        return slot(e, e.code, ref ? SlotFlag::Reference : pass == Pass::Value && formal->managed ? SlotFlag::Move : 0);
    }
    case Variable: return target();
    case Reinterpret: return cpp::prefix('*', cpp::pointer_cast(formal, cpp::address(target())));
    case Address: return cpp::cast(writable() ? StringView("void*") : StringView("const void*"), cpp::address(e.type, target()));
    case Temporary: return cpp::compute("ps_const_address", {slot(e, e.code, 0, "arg")});
    case TextData: return cpp::query(slot(e, e.code, 0, "arg"), "data");
    case Element: return cpp::make(formal, {cpp::pointer_cast(formal->base, cpp::address(target())), "1"});
    case Elements: {
        if (e.rest->items.empty()) return cpp::braces(formal);
        // PsOpen refers to the array, so both must last through the call.
        // The array's initializer already evaluates its items in order.
        const auto& list = e.rest->items;
        Vec<Code> items;
        for (const Expr& item : list) items.push_back(item.code);
        String type = "PsArray<" + formal->base->cpp + "," + std::to_string(list.size()) + ">{";
        return cpp::make(formal, {slot(e, cpp::splice(Level::Primary, {type, cpp::list(items), "}"}), 0, "arg")});
    }
    case Dynamic: {
        Code data = slot(e, e.code, 0, "arg");
        return length ? cpp::make(formal, {cpp::query(data, "data"), length}) : cpp::make(formal, {data});
    }
    case Array: return cpp::make(formal, {slot(e, e.code, e.lvalue ? SlotFlag::Reference : 0)});
    case Slice: {
        if (!steps) return e.code;
        const Expr& array = e.rest->items[0];
        Code data = slot(array, array.code, array.lvalue && array.type->kind == Kind::Array ? SlotFlag::Reference : 0);
        Code view = cpp::checked("ps_slice", {cpp::make(formal, {data}), length ? length : bound_value(),
                                           cpp::flag(e.origin->mode.range_check)});
        // A separately scheduled length may be evaluated after the address.
        return length ? view : slot(e.rest->items[1], view, 0, "arg");
    }
    }
    __builtin_unreachable();
}

} // namespace Ftl::Pascal::calls
