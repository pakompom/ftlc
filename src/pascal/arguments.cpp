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

String Actual::bound_value() const {
    if (form == Slice) return operand.rest->items[1].code.text;
    return operand.code.primary() + ".size()";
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
        if (x.pass != Pass::Var || (x.formal != text.formal && x.formal->kind != Kind::Untyped)) continue;
        const Symbol* target = variable(x.operand);
        if (!source || !target || source == target) return true;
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

String Actual::lower(Parser& p, String* storage, const String& length) const {
    const Expr& e = operand;
    auto save = [&](const Expr& value, Type* type, const Code& code, bool ref) {
        return storage ? p.capture(*storage, value, type, code, ref) : code;
    };
    auto hold = [&](String code) {
        if (!storage) return code;
        String temp = p.fresh("arg");
        *storage += "auto " + temp + "=" + code + ";";
        return temp;
    };
    auto target = [&] {
        return save(e, e.type, writable() ? e.target() : e.code, true);
    };
    switch (form) {
    case Value: {
        bool ref = pass == Pass::ConstRef || (pass == Pass::Const &&
            (formal->kind == Kind::Record || formal->kind == Kind::Array || formal->kind == Kind::ShortString ||
             formal->kind == Kind::Variant));
        String value = save(e, formal, e.code, ref).text;
        return storage && pass == Pass::Value && formal->managed ? "std::move(" + value + ")" : value;
    }
    case Variable: return target().text;
    case Reinterpret: return cpp::prefix('*', cpp::cast(formal->cpp + "*", cpp::address(target()))).text;
    case Address: return cpp::cast(writable() ? "void*" : "const void*", cpp::address(target())).text;
    case Temporary: return "ps_const_address(" + hold(e.code.text) + ")";
    case TextData: return hold(e.code.primary()) + ".data()";
    case Element: return formal->cpp + "(" + cpp::cast(formal->base->cpp + "*", cpp::address(target())).text + ",1)";
    case Elements: {
        if (e.rest->items.empty()) return formal->cpp + "{}";
        // PsOpen borrows the backing array, so keep it alive through the call.
        String list;
        bool capture_list = false;
        if (storage) for (auto& item : e.rest->items) capture_list |= bool(item.rest->borrow);
        for (auto& item : e.rest->items) {
            if (capture_list && !item.constant && !item.literal) list += save(item, item.type, item.code, false).text;
            else list += item.code.text;
            list += ",";
        }
        String data = hold("PsArray<" + formal->base->cpp + "," + std::to_string(e.rest->items.size()) + ">{{" + list + "}}");
        return formal->cpp + "(" + data + ")";
    }
    case Dynamic: {
        String data = hold(e.code.text);
        if (length.empty()) return formal->cpp + "(" + data + ")";
        return formal->cpp + "(" + Code(data).primary() + ".data()," + length + ")";
    }
    case Array: {
        String data = save(e, e.type, e.code, e.lvalue).text;
        return formal->cpp + "(" + data + ")";
    }
    case Slice: {
        if (!storage) return e.code.text;
        auto& array = e.rest->items[0];
        String data = save(array, array.type, array.code, array.lvalue && array.type->kind == Kind::Array).text;
        String view = "ps_slice(" + formal->cpp + "(" + data + ")," +
            (length.empty() ? bound_value() : length) + "," + (e.origin->mode.range_check ? "true" : "false") + ")";
        // A separately scheduled length may be evaluated after the address.
        return length.empty() ? hold(std::move(view)) : view;
    }
    }
    __builtin_unreachable();
}

} // namespace Ftl::Pascal::calls
