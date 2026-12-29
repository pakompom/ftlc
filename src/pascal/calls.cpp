// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

namespace calls {

// Rank conversions by severity before comparing distances. A single
// narrowing conversion cannot win against several widening conversions.
enum Match { Invalid = -1, Exact, Equivalent, Convert1, Convert2, Convert3, Convert4 };

struct Rank {
    unsigned count[Convert4 + 1]{};
    // Distances between full Int64 and QWord ranges need a carry bit
    // when several parameters widen in the same call.
    u64 distance = 0;
    unsigned carry = 0, sign = 0, precision = 0, depth = 0;

    void add(u64 delta) {
        distance += delta;
        carry += distance < delta;
    }
    int compare(const Rank& other) const {
        for (int i = Convert4; i >= Convert1; --i)
            if (count[i] != other.count[i]) return count[i] < other.count[i] ? -1 : 1;
        if (count[Exact] != other.count[Exact]) return count[Exact] > other.count[Exact] ? -1 : 1;
        if (count[Equivalent] != other.count[Equivalent]) return count[Equivalent] < other.count[Equivalent] ? -1 : 1;
        if (carry != other.carry) return carry < other.carry ? -1 : 1;
        if (distance != other.distance) return distance < other.distance ? -1 : 1;
        if (sign != other.sign) return sign < other.sign ? -1 : 1;
        if (precision != other.precision) return precision < other.precision ? -1 : 1;
        return int(depth) - int(other.depth);
    }
};

// FPC infers the smallest ordinal that contains an integer literal when
// resolving overloads. This does not change arithmetic promotion rules.
static Type* argument_type(Compiler& c, const Expr& e) {
    if (e.is_type && e.type->kind == Kind::Class) return c.meta(e.type);
    if (e.literal && e.constant && e.type->kind == Kind::Int) {
        if (e.type->uns && e.value < 0) return c.b.u64;
        for (int bytes : {1, 2, 4}) {
            i64 limit = i64(1) << (bytes * 8 - 1);
            if (e.value >= -limit && e.value < limit) return c.integer(bytes, false);
            if (e.value >= 0 && e.value < 2 * limit) return c.integer(bytes, true);
        }
        return c.b.i64;
    }
    if (e.literal && e.real) {
        double d = x87_to_f64(*e.real);
        return (double)(float)d == d ? c.b.single : c.b.dbl;
    }
    if (e.untyped_address || e.type == c.b.nil) return c.b.ptr;
    return e.type;
}

static Match cost(Compiler& c, const Expr& arg, Type* t, bool ref, Rank& rank) {
    Type* a = argument_type(c, arg);
    if (ref && !arg.writable_argument(t)) return Invalid;
    if (arg.sym && arg.sym->routine && t->kind == Kind::Proc)
        return callback_target(arg, t) ? (arg.untyped_address ? Convert1 : Equivalent) : Invalid;
    if (arg.bare_routine()) {
        Overloads choices(arg);
        while (auto* s = choices.next()) {
            auto* r = s->routine;
            if (r->params.empty() || r->params[0].def)
                return cost(c, Expr(r->result, {}), t, ref, rank);
        }
        return Invalid;
    }
    if (a == t) return Exact;
    if (a->kind == Kind::Proc && t->kind != Kind::Proc && t->kind != Kind::Untyped) {
        if (!a->params.empty() && !a->params[0].def) return Invalid;
        Match level = cost(c, Expr(a->result, {}), t, ref, rank);
        return level == Exact ? Equivalent : level;
    }
    if (t->kind == Kind::Untyped) return arg.lvalue || a->str() ? Convert1 : Invalid;
    if (t->kind == Kind::Open) {
        if (a == c.b.set) {
            if (t->base == c.b.vararg) return Convert4;
            Match worst = Equivalent;
            for (const Expr& item : arg.items) {
                Match level = cost(c, item, t->base, false, rank);
                if (level < 0) return Invalid;
                worst = max(worst, level);
            }
            return worst;
        }
        if (a->array() && same_storage(a->base, t->base)) return Equivalent;
        if (same_storage(a, t->base)) return Convert1;
        return Invalid;
    }
    if (same_storage(a, t)) return Equivalent;
    if (ref) return Invalid;
    if (a->kind == Kind::Int && t->kind == Kind::Int) {
        if (a->low < t->low || u64(a->high) > u64(t->high)) return Convert3;
        rank.add(u64(a->low) - u64(t->low));
        rank.add(u64(t->high) - u64(a->high));
        rank.sign += a->uns != t->uns;
        return Equivalent;
    }
    if (a->ordinal() && t->ordinal()) return compatible_ordinal(a, t) ? Convert1 : Invalid;
    if (a->real() && t->real()) {
        rank.precision += t->bytes < a->bytes ? 16 : 1;
        return Equivalent;
    }
    if (a->kind == Kind::Int && t->real()) return t->bytes == 4 ? Convert3 : Convert4;
    if (arg.type == c.b.nil && (t->kind == Kind::Proc || t->kind == Kind::Interface ||
                                t->kind == Kind::Dynamic || t->pointer())) return Convert1;
    if (a->kind == Kind::ClassRef && t->kind == Kind::ClassRef) {
        a = a->base;
        t = t->base;
    }
    if (a->kind == Kind::Class && t->kind == Kind::Class) {
        int depth = 1;
        for (Type* parent = a->base; parent; parent = parent->base, ++depth)
            if (parent == t) { rank.depth += depth; return Convert1; }
        return Invalid;
    }
    if (t->str()) {
        if (a->str()) return t->wide == a->wide ? Convert1 : Convert4;
        if (a->kind == Kind::Char) return t->kind == Kind::ShortString ? Convert1 : t->wide == a->wide ? Convert2 : Convert3;
        if ((a->kind == Kind::Pointer || a->kind == Kind::Array) && a->base->kind == Kind::Char)
            return t->wide == a->base->wide ? Convert1 : Convert3;
    }
    if (t->kind == Kind::Pointer && t->base->kind == Kind::Char) {
        if (a->kind == Kind::Char && arg.constant) return t->base->wide ? Convert2 : Convert1;
        if (a->str() && arg.literal) return t->base->wide == a->wide ? Convert2 : Convert3;
    }
    if (t->kind == Kind::Pointer && a->kind == Kind::Array && a->low == 0 && same_storage(a->base, t->base))
        return Convert1;
    if (a->pointer() && t->pointer()) return a == c.b.ptr || t == c.b.ptr ? Convert1 : Invalid;
    if (a->kind == Kind::Set && t->kind == Kind::Set) {
        Type* element = a == c.b.set ? arg.set_element : a->base;
        return !element || compatible_ordinal(t->base, element) ? Convert1 : Invalid;
    }
    if (a == c.b.ptr && t->kind == Kind::Proc && !t->of_object) return Convert1;
    if (t->kind == Kind::Char && arg.literal && a->str() && utf16_literal(arg.text).size() == 1) return Convert1;
    if (t->kind == Kind::Interface && (a->kind == Kind::Class || a->kind == Kind::Interface) && inherits(a, t)) return Convert1;
    return Invalid;
}

static String spelling(Symbol* sym) {
    return sym->at && sym->at->text() == sym->name ? sym->at->spelling() : sym->name;
}

static String parameters(const Routine* r) {
    String text;
    for (const Param& p : r->params) {
        if (!text.empty()) text += "; ";
        if (p.pass == Pass::Var) text += "var ";
        if (p.pass == Pass::Out) text += "out ";
        if (p.pass == Pass::Const) text += "const ";
        if (p.pass == Pass::ConstRef) text += "constref ";
        text += display_type(p.type);
        if (p.def) text += " = ...";
    }
    return "(" + text + ")";
}

static bool same_call_signature(const Vec<Param>& a, const Vec<Param>& b) {
    if (!same_parameter_types(a, b)) return false;
    auto pass = [](Pass v) { return v == Pass::Const ? Pass::Value : v; };
    for (usize i = 0; i < a.size(); ++i)
        if (pass(a[i].pass) != pass(b[i].pass)) return false;
    return true;
}

static Routine* resolve(Parser& p, const Expr& callee, const Vec<Expr>& args, At at) {
    Compiler& c = p.c;
    Symbol* sym = callee.sym;
    if (callee.bound_accessor) return sym->routine;
    Routine* found = nullptr;
    Routine* tie = nullptr;
    Rank best;
    Overloads choices(callee);
    const bool multiple = choices.multiple();
    // A unit's overload group belongs to the interface if it first
    // declared the name, even when the implementation adds more choices.
    bool method = sym->routine->owner;
    Scope* nearest = method ? nullptr : sym->scope;
    if (!method && callee.candidates) {
        Module* unit = nearest->module;
        if (unit && nearest == unit->impl && unit->exports->local(sym->name, p.binding_limit))
            nearest = unit->exports;
    }
    auto accepts = [&](Symbol* item) {
        if (item != sym && !p.scope->accessible(item, callee.owner)) return false;
        auto& params = item->routine->params;
        if (args.size() > params.size()) return item->routine->varargs;
        return args.size() == params.size() || params[args.size()].def != nullptr;
    };
    while (auto* item = choices.next()) {
        if (!accepts(item)) continue;
        Routine* r = item->routine;
        auto& params = r->params;
        if (!multiple) return r;
        // The nearest class is the first with a visible candidate of the
        // right arity. Suppress redeclarations only after both checks.
        if (!nearest) nearest = item->scope;
        if (method && item->scope != nearest) {
            Overloads earlier(callee);
            bool hidden = false;
            while (auto* x = earlier.next()) {
                if (x == item) break;
                if (accepts(x) && same_call_signature(params, x->routine->params)) { hidden = true; break; }
            }
            if (hidden) continue;
        }
        Rank rank;
        bool valid = true;
        for (usize i = 0; i < min(args.size(), params.size()); ++i) {
            auto& param = params[i];
            Match level = cost(c, args[i], param.type, param.pass == Pass::Var || param.pass == Pass::Out, rank);
            if (level == Invalid) { valid = false; break; }
            ++rank.count[level];
        }
        if (!valid) continue;
        // FPC adds one unit of ordinal distance outside the scope that
        // supplied the name. An outer value parameter can still win when
        // a nearer var parameter cannot accept the actual.
        if ((method || callee.candidates) && item->scope != nearest) rank.add(1);
        int how = found ? rank.compare(best) : -1;
        if (how < 0) {
            best = rank;
            found = r;
            tie = nullptr;
        } else if (!how) tie = r;
    }
    if (tie) error(*at, "ambiguous call to '" + spelling(sym) + "' matches " + parameters(found) + " and " +
                   parameters(tie), tie->at, "matching overload declared here");
    return found;
}

static String actual(Parser& p, Expr& e, const Param& param) {
    Type* t = param.type;
    bool ref = param.pass == Pass::Var || param.pass == Pass::Out;
    At at = e.origin ? e.origin : p.pos;
    if (ref && !e.writable_argument(t))
        error(*at, "expected a writable variable for '" + param.name + "'", param.at, "parameter declared here");
    if (t->kind == Kind::Untyped) {
        if (!e.lvalue && !e.is_type && e.type->str()) return "(" + e.code + ").data()";
        if (!e.lvalue) error(*at, "expected a variable for untyped parameter '" + param.name + "'",
                             param.at, "parameter declared here");
        return String(ref ? "(void*)&(" : "(const void*)&(") + (ref ? e.target() : e.code) + ")";
    }
    if (t->kind == Kind::Open && same_storage(argument_type(p.c, e), t->base)) {
        // A single element of the exact type is an open array of length one.
        if (e.lvalue) return t->cpp + "((" + t->base->cpp + "*)&(" + (ref ? e.target() : e.code) + "),1)";
        return t->cpp + "(PsArray<" + t->base->cpp + ",1>{{" + p.convert(e, t->base).code + "}})";
    }
    if (ref && t->kind != Kind::Open) {
        if (same_storage(e.type, t)) return e.target();
        if (e.type->kind == Kind::Untyped)
            return "(*(" + t->cpp + "*)&(" + e.target() + "))";
        error(*at, "wrong variable type for '" + param.name + "', expected '" + display_type(t) +
              "' but got '" + display_type(e.type) + "'", param.at, "parameter declared here");
    }
    Expr converted = p.convert(e, t);
    e.borrow = std::move(converted.borrow);
    return std::move(converted.code);
}

} // namespace calls

Shared<const PointerBorrow> PointerBorrow::offset(Type* ptr, String index, bool subtract, bool index_first) const {
    auto plan = std::make_shared<PointerBorrow>(*this);
    plan->offsets.push_back({ptr, std::move(index), subtract, index_first});
    return plan;
}

String PointerBorrow::capture(Parser& p, String& prefix, const String& held) const {
    auto save = [&](const String& value) {
        String name = p.fresh();
        prefix += "auto " + name + "=(" + value + ");";
        return name;
    };
    // Descend from the outermost operator, then project from the base out.
    // Evaluate each index on the side of its base selected by Pascal order.
    Vec<String> early(offsets.size());
    for (usize i = offsets.size(); i; --i)
        if (offsets[i - 1].index_first) early[i - 1] = save(offsets[i - 1].index);
    prefix += "auto " + held + "=(" + initializer + ");";
    String value = held + (access == Access::Raw ? ".raw()" : ".data()");
    for (usize i = 0; i < offsets.size(); ++i) {
        const auto& step = offsets[i];
        const String& index = step.index_first ? early[i] : step.index;
        String type = step.pointer == p.b.ptr ? "unsigned char*" : step.pointer->cpp;
        value = save("((" + type + ")" + value + ")" + (step.subtract ? "-" : "+") + "(" + index + ")");
    }
    return value;
}

String PointerBorrow::project(Parser& p, Type* pointer) const {
    // A statement expression ends before its consumer. Carry the allocation
    // out alongside the address when the offset needs ordered evaluation.
    String prefix, held = p.fresh();
    String ptr = capture(p, prefix, held);
    String pair = "PsProjected<" + owner->cpp + ">{std::move(" + held + ")," + ptr + "}";
    return "((" + pointer->cpp + ")" + p.sequenced(prefix, pair) + ".address)";
}

String Parser::capture(String& prefix, const Expr& e, Type* t, const String& value, bool ref) {
    String temp = fresh();
    // A pointer into a computed string or array cannot outlive the full
    // expression that made it. Save its owner through the consuming operation.
    if (e.borrow) {
        if (e.lvalue && ref) return "(*(" + t->cpp + "*)" + e.borrow->capture(*this, prefix, temp) + ")";
        if (!e.lvalue && t->kind == Kind::Pointer)
            return "((" + t->cpp + ")" + e.borrow->capture(*this, prefix, temp) + ")";
    }
    prefix += String(ref ? "auto&& " : "auto ") + temp + "=(" + value + ");";
    return temp;
}

String Parser::sequenced(const String& prefix, const String& code) const {
    // FTLC supports statement expressions inside functions. Sequence the
    // locals in this frame to avoid a closure and a function per expression.
    return proc ? "({" + prefix + code + ";})" : "([&](){" + prefix + "return " + code + ";}())";
}

static String nested_name(Routine* caller, Routine* target, At at) {
    if (caller == target->parent) return caller->cpp + "_env." + target->cpp;
    // Siblings (including mutually recursive routines) are methods on the
    // same frame. Only calls further out need explicit links between frames.
    String path;
    for (auto* frame = caller ? caller->parent : nullptr; frame != target->parent; frame = frame->parent) {
        if (!frame || !frame->parent) error(*at, "nested routine is outside its enclosing scope");
        frame->needs_parent = true;
        path += "ps_parent.";
    }
    return path + target->cpp;
}

Expr Parser::call(Expr callee, Vec<Expr> args) {
    Symbol* s = callee.sym;
    At call_at = callee.origin ? callee.origin : pos;
    if (s && s->role == Role::Intrinsic) {
        if (uses_in_statement) intrinsic_access(s->name, args);
        if (args.size() == 1 && args[0].prepared_call) {
            const String& name = s->name;
            if (name == "abs" || name == "sqr" || name == "sqrt" || name == "round" || name == "trunc" ||
                name == "int" || name == "frac" || name == "odd" || name == "chr" || name == "ord" ||
                name == "succ" || name == "pred" || name == "sin" || name == "cos" || name == "exp" ||
                name == "ln" || name == "arctan")
                return prepared_unary(std::move(args[0]), [&](Expr v) { return intrinsic(name, {v}, call_at); });
        }
        Expr value = intrinsic(s->name, std::move(args), call_at);
        value.terminates = s->name == "halt";
        return value;
    }
    Routine* r = nullptr;
    if (s && s->role == Role::Routine) {
        r = calls::resolve(*this, callee, args, call_at);
        if (!r) {
            String types;
            for (const Expr& arg : args) {
                if (!types.empty()) types += ", ";
                types += display_type(arg.type);
            }
            error(*call_at, "no matching overload of '" + calls::spelling(s) + "' for " + std::to_string(args.size()) +
                  (args.size() == 1 ? " argument" : " arguments") + (types.empty() ? "" : " (" + types + ")"), s->at,
                  Overloads(callee).multiple() ? "one of the overloads is declared here" : "routine declared here");
        }
        if (callee.owner && (callee.type_receiver || callee.owner->kind == Kind::ClassRef) &&
            !r->class_method && !r->is_static && !r->constructor)
            error(*call_at, "instance method requires an object", r->at, "method declared here");
    } else if (callee.type->kind != Kind::Proc) error(*call_at, "expected a procedure or function");
    const auto& params = r ? r->params : callee.type->params;
    if (!r && (args.size() > params.size() || (args.size() < params.size() && !params[args.size()].def)))
        error(*call_at, "wrong number of arguments for procedure variable");
    for (usize i = args.size(); i < params.size(); ++i) {
        if (!params[i].def) fail("missing argument '" + params[i].name + "'");
        args.push_back(params[i].def->value);
    }
    Convention cc = r ? r->convention : callee.type->convention;
    bool pascal = cc == Convention::Pascal;
    bool cdecl = !pascal && cc != Convention::Default && cc != Convention::Register;
    Module* unit = r && r->sym ? r->sym->scope->module : nullptr;
    bool selector = r && (r->saved_selector ||
        (unit && unit->builtin && unit->name == "math" && (r->name == "min" || r->name == "max")));
    unsigned reserved = r && r->owner && !r->is_static ? (r->constructor ? 2 : 1) : 0;
    bool bound = !r && callee.type->of_object;
    if (bound) reserved = 1;
    Vec<Argument> info;
    Vec<String> actuals;
    bool effects = callee.effect;
    usize prepared = 0;
    for (usize i = 0; i < args.size(); ++i) {
        Expr& e = args[i];
        Type* t = i < params.size() ? params[i].type : e.type;
        if (t->kind != Kind::Proc && t->kind != Kind::Untyped && !e.is_type &&
            (e.bare_routine() || e.type->kind == Kind::Proc)) e = call(std::move(e), {});
        if (pos->mode.delphi_order && e.prepared_call) {
            prepared = i + 1;
            auto& plan = prepared_calls[e.prepared_call - 1];
            e.code = std::move(plan.value);
            e.demand = plan.demand;
        }
        auto pass = i < params.size() ? params[i].pass : Pass::Value;
        if (pass == Pass::Var) access(e, Access::Address);
        if (pass == Pass::Out) access(e, Access::Write);
        bool byref = pass == Pass::Var || pass == Pass::Out || pass == Pass::ConstRef;
        bool real = !byref && t->real();
        bool reg = byref || !(real || (t->kind == Kind::Int && t->bytes == 8));
        Demand demand = e.demand;
        if (demand.bound && t->ordinal() && t->bytes == 4) demand.calllike = true;
        if (real && e.type->real() && (t->extended != demand.extended ||
            (!t->extended && t->bytes != e.type->bytes))) demand.calllike = false;
        if (!byref && !e.constant && e.type->ordinal()) {
            if (real) {
                demand.score |= 0x41;
                demand.calllike = false;
            }
            if (t->ordinal() && e.type->bytes != t->bytes) {
                // An implicit conversion, e.g. Integer to Word, prevents
                // early capture before a later conditional inline. A bound
                // may still have its original source width on this target.
                if (!demand.bound && !demand.string_length) demand.calllike = false;
                demand.score |= 0x40;
                if (t->bytes == 1) demand.score |= 4;
                if (t->bytes == 8 || e.type->bytes == 8) demand.score |= 0xc00;
            }
        }
        info.push_back({demand, reg, real});
        actuals.push_back(i < params.size() ? calls::actual(*this, e, params[i]) : e.code);
        effects |= e.effect;
    }

    // Expand saved inline results in declaration order before planning
    // register or stack arguments. For a nested call only its preparations
    // move here. Its own invocation still competes with the other arguments.
    auto by_reference = [&](usize i) {
        if (i >= params.size()) return false;
        const Param& p = params[i];
        return p.pass == Pass::Var || p.pass == Pass::Out || p.pass == Pass::ConstRef ||
            (p.pass == Pass::Const && p.type->kind == Kind::Record);
    };
    auto managed_out = [&](usize i) {
        if (i >= params.size() || params[i].pass != Pass::Out) return false;
        Type* t = params[i].type;
        return (t->kind == Kind::Untyped ? args[i].type : t)->managed;
    };
    auto early = [&](usize i) {
        return i < prepared && ((args[i].prepared_call && info[i].demand.selector) ||
            (i + 1 < prepared && info[i].demand.calllike));
    };
    String before;
    for (usize i = 0; i < prepared; ++i) {
        if (managed_out(i)) continue;
        if (args[i].prepared_call) before += prepared_calls[args[i].prepared_call - 1].prefix;
        if (!early(i) || (args[i].prepared_call && info[i].demand.selector)) continue;
        Type* t = i < params.size() ? params[i].type : args[i].type;
        actuals[i] = capture(before, args[i], t, actuals[i], by_reference(i));
        info[i].demand.score = 0;
    }

    // Preserve Pascal evaluation order explicitly while keeping references
    // bound to the original storage, including unaligned and aliased values.
    String prefix, finalize;
    Vec<String> saved, output_locations;
    bool receiver = pos->mode.delphi_order && r && reserved && !callee.receiver.empty() &&
        callee.receiver != "ps_self" && !r->constructor;
    bool sequence = effects && (args.size() > 1 || ((!r || receiver) && !args.empty()));
    // Ordinarily the caller finalizes each managed out argument before
    // evaluating ordinary arguments. Delphi scheduling captures addresses
    // alongside the other arguments first, then clears in declaration order.
    // Keep both phases inside this call, even when it is itself an argument.
    for (usize i = 0; i < args.size(); ++i) {
        if (!managed_out(i)) continue;
        Type* t = params[i].type;
        bool untyped = t->kind == Kind::Untyped;
        String temp = fresh("ps_out");
        String bind = String(t->kind == Kind::Open ? "auto " : "auto& ") + temp + "=(" +
            (untyped ? args[i].target() : actuals[i]) + ");";
        if (sequence && pos->mode.delphi_order) {
            if (output_locations.empty()) output_locations.resize(args.size());
            output_locations[i] = std::move(bind);
            finalize += temp + ".ps_clear();";
        } else prefix += bind + temp + ".ps_clear();";
        actuals[i] = untyped ? "(void*)&" + temp : temp;
    }
    if (sequence) {
        bool schedule = pos->mode.delphi_order && !pascal;
        if (selector && pos->mode.delphi_order) saved.resize(args.size());
        Vec<Argument> slots;
        Vec<usize> source;
        Vec<String> lengths(args.size());
        if (receiver) {
            // An explicit method receiver competes for a register just like
            // the first argument. Record methods operate on the original cell.
            slots.push_back({callee.demand});
            source.push_back(args.size() + 1);
        }
        for (usize i = 0; i < args.size(); ++i) {
            slots.push_back(info[i]);
            source.push_back(i);
            if (i < params.size() && params[i].type->kind == Kind::Open &&
                args[i].type->kind == Kind::Dynamic) {
                // The hidden bound can precede a resize that changes the
                // data pointer. A computed array must be evaluated once.
                Demand count = args[i].demand;
                count.score |= 0x1c47;
                if (args[i].lvalue && !args[i].effect) {
                    lengths[i] = fresh("len");
                    slots.push_back({count});
                    source.push_back(i);
                } else slots.back().demand = count;
            }
        }
        if (!r && schedule) {
            slots.push_back({callee.demand, true, false, true});
            source.push_back(args.size());
        }
        Vec<usize> order;
        if (schedule) order = argument_order(slots, reserved - unsigned(receiver), cdecl);
        else for (usize j = 0; j < slots.size(); ++j) order.push_back(j);
        for (usize j : order) {
            usize i = source[j];
            if (i == args.size() + 1) {
                if (j != order.back()) {
                    String temp = fresh("self");
                    prefix += String(r->owner->record_receiver() ? "auto&& " : "auto ") + temp +
                        "=(" + callee.receiver + ");";
                    callee.receiver = temp;
                }
                continue;
            }
            if (i == args.size()) {
                // Evaluate a field's base now but use the pointer held in
                // that field at call time. Indexed targets save the value.
                bool field = callee.sym && callee.sym->role == Role::Field;
                String temp = fresh("fn");
                prefix += String(field ? "auto&& " : "auto ") + temp + "=(" + callee.code + ");";
                callee.code = temp;
                continue;
            }
            if (managed_out(i)) {
                if (!output_locations.empty()) {
                    if (!saved.empty()) saved[i] += output_locations[i];
                    prefix += output_locations[i];
                    output_locations[i].clear(); // the hidden array bound shares this view
                }
                continue;
            }
            if (early(i) || args[i].constant || args[i].literal || args[i].is_type) continue;
            auto* param = i < params.size() ? &params[i] : nullptr;
            if (param && param->type->kind == Kind::Untyped) continue;
            usize start = prefix.size();
            if (param && param->type->kind == Kind::Open) {
                if (args[i].type->kind != Kind::Dynamic) continue;
                if (j && source[j - 1] == i) {
                    prefix += "auto " + lengths[i] + "=(" + args[i].code + ").size();";
                } else {
                    String held = fresh("array");
                    prefix += "auto " + held + "=(" + args[i].code + ");";
                    String n = lengths[i].empty() ? held + ".size()" : lengths[i];
                    actuals[i] = param->type->cpp + "(" + held + ".data()," + n + ")";
                }
            } else {
                actuals[i] = capture(prefix, args[i], param ? param->type : args[i].type, actuals[i], by_reference(i));
            }
            if (!saved.empty()) saved[i] += prefix.substr(start);
        }
    }
    Type* ret = r ? r->result : callee.type->result;
    c.reference(r);
    String code;
    if (r && r->owner) {
        if (r->constructor && callee.owner && callee.owner->kind == Kind::ClassRef && !callee.inherited)
            ret = callee.owner->base;
        code = emit_call(r, callee, actuals);
    } else {
        String name = r ? r->cpp : "(" + callee.code + ")";
        if (r && r->nested && !r->external) name = nested_name(proc, r, call_at);
        if (name == "ps_power" || name == "ps_intpower" || name == "ps_acos" || name == "ps_asin" ||
            name == "ps_acos_single" || name == "ps_asin_single") {
            bool pc24_math = pos->mode.pc24;
            for (auto& s : c.options.defines) if (fold(s) == "fpc_use_pc24_math") pc24_math = true;
            for (auto& s : c.options.undefines) if (fold(s) == "fpc_use_pc24_math") pc24_math = false;
            if (pc24_math) name.insert(3, "pc_");
        }
        code = name + "(";
        for (usize i = 0; i < args.size(); ++i) {
            if (i) code += ",";
            code += actuals[i];
        }
        code += ")";
    }
    prefix += finalize;
    u32 plan = 0;
    if (pos->mode.delphi_order && selector) {
        String preparation = before;
        for (auto& s : saved) preparation += s;
        preparation += saved.empty() ? prefix : finalize;
        String temp = fresh();
        preparation += "auto " + temp + "=(" + code + ");";
        Demand stored;
        stored.selector = true;
        prepared_calls.push_back({std::move(preparation), std::move(temp), stored});
        plan = prepared_calls.size();
    }
    if (!prefix.empty()) code = sequenced(prefix, code);
    if (!before.empty()) {
        if (!selector && ret != b.nothing) {
            prepared_calls.push_back({before, code, {}});
            plan = prepared_calls.size();
        }
        code = sequenced(before, code);
    }
    Expr e(ret, std::move(code));
    e.prepared_call = plan;
    e.terminates = r && r->no_return;
    e.effect = true;
    e.invoked = true;
    e.demand = call_demand(info, reserved, cdecl || pascal, r ? 0 : callee.demand.score, bound);
    if (r && reserved) e.demand.score |= callee.demand.score;
    e.demand.extended = ret->extended;
    e.demand.calllike = true;
    e.demand.selector = selector;
    if (plan && !selector) prepared_calls[plan - 1].demand = e.demand;
    return e;
}

} // namespace Ftl::Pascal
