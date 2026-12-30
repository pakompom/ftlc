// MIT License, see LICENSE
#include "pascal/arguments.h"
#include "pascal/groups.h"
#include "pascal/variants.h"

namespace Ftl::Pascal {

namespace calls {

// What a conversion can lose, from the least to the most. A call with fewer
// losses of the worst kind is better, whatever happens to its other arguments.
enum class Loss : u8 {
    None,
    Widened,     // a larger range of the same kind of number
    Adapted,     // another view of the same value, or Currency for an integer
    Rebuilt,     // text or an amount in a new representation of its size
    Narrowed,    // a type without room for every value
    Approximate, // an integer as Double, or text for another alphabet
    Foreign,     // hardly related types
    Untyped,     // a parameter without a type, or text cut to a ShortString
    Boxed,       // to or from a Variant
    Custom       // an assignment operator of the program
};

struct Conversion {
    Loss loss = Loss::None;
    u128 distance = 0; // within one kind of loss, e.g. the numbers added to a range
    u32 ties = 0;      // only decides between otherwise equal calls
    bool preferred = false; // before any distance, for literals and lists without a type of their own
};
static Conversion preferred(Loss loss) { return {loss, 0, 0, true}; }
using Fit = Optional<Conversion>; // empty if the argument cannot be passed

// The sum over all arguments. The counts of each kind of loss share one
// integer, the worst kind in the highest digits.
struct Score {
    u128 losses = 0;
    u32 preferred = 0;
    u128 distance = 0;
    u32 ties = 0;
    void add(const Conversion& x) {
        if (x.loss != Loss::None) losses += u128{1} << (8 * (u32(x.loss) - 1));
        preferred += x.preferred;
        distance += x.distance;
        ties += x.ties;
    }
    int compare(const Score& x) const {
        if (losses != x.losses) return losses < x.losses ? -1 : 1;
        if (preferred != x.preferred) return preferred > x.preferred ? -1 : 1;
        if (distance != x.distance) return distance < x.distance ? -1 : 1;
        return ties < x.ties ? -1 : ties > x.ties;
    }
};

static Type* argument_type(Compiler& c, const Expr& e) {
    if (e.is_type && e.type->kind == Kind::Class) return c.meta(e.type);
    if (e.untyped_address || e.type == c.b.nil) return c.b.ptr;
    return e.type;
}

// A subrange is a view of the type that stores it, a signed one if all its values fit.
static bool stored_unsigned(const Type* t) { return t->uns && (!t->base || u64(t->high) >> (8 * t->bytes - 1)); }

// Conversions between numbers. A wider range costs the numbers it adds, so the
// nearest type wins, and a change of sign settles a draw. Among the real types
// one more step up counts as 1 and one down as 16.
static Fit fit_number(const Type* a, const Type* t) {
    if (a->kind == Kind::Int && t->kind == Kind::Int) {
        bool fits = t->uns ? (a->uns || a->low >= 0) && u64(a->high) <= u64(t->high) && u64(a->low) >= u64(t->low)
                           : a->low >= t->low && !(a->uns && a->high < 0) && a->high <= t->high;
        if (!fits) {
            bool view = (a->base || t->base) && a->bytes == t->bytes && stored_unsigned(a) == stored_unsigned(t);
            return Conversion{view ? Loss::Adapted : Loss::Narrowed};
        }
        auto wide = [](const Type* x, i64 n) { return x->uns ? __int128(u64(n)) : __int128(n); };
        return Conversion{Loss::Widened, u128(wide(a, a->low) - wide(t, t->low)) + u128(wide(t, t->high) - wide(a, a->high)),
                          u32(a->uns != t->uns)};
    }
    if (a->kind == Kind::Int) {
        if (t->currency) return Conversion{a->uns && a->bytes == 8 ? Loss::Narrowed : Loss::Adapted};
        return Conversion{t->bytes == 4 ? Loss::Narrowed : Loss::Approximate};
    }
    if (!t->real()) return {};
    if (a->currency || t->currency) return Conversion{t->bytes == 4 ? Loss::Narrowed : Loss::Rebuilt};
    return Conversion{Loss::Widened, t->bytes > a->bytes ? 1u : 16u};
}

// Text comes as characters, strings, pointers and arrays of characters.
enum class Text : u8 { None, Char, WideChar, Short, Narrow, Wide, Pointer, WidePointer, Array, WideArray };
static Text text_kind(const Type* t) {
    if (t->kind == Kind::Char) return t->wide ? Text::WideChar : Text::Char;
    if (t->kind == Kind::ShortString) return Text::Short;
    if (t->kind == Kind::String) return t->wide ? Text::Wide : Text::Narrow;
    if (!t->base || t->base->kind != Kind::Char) return Text::None;
    if (t->kind == Kind::Pointer) return t->base->wide ? Text::WidePointer : Text::Pointer;
    if (t->kind == Kind::Array) return t->base->wide ? Text::WideArray : Text::Array;
    return Text::None;
}

static Fit fit_text(const Expr& arg, Type* a, Type* t) {
    using enum Loss;
    Text from = text_kind(a), to = text_kind(t);
    if (from == Text::None || to == Text::None) return {};
    if (a->kind == Kind::Pointer && t->kind == Kind::Array) return same_storage(a->base, t->base) ? Fit(Conversion{Adapted}) : Fit();
    bool array = to == Text::Array || to == Text::WideArray, constant = arg.constant || arg.literal;
    auto pick = [&](Loss narrow_char, Loss wide_char, Loss brief, Loss narrow, Loss wide) -> Fit {
        switch (to) {
            case Text::Char: return Conversion{narrow_char};
            case Text::WideChar: return Conversion{wide_char};
            case Text::Short: return Conversion{brief};
            case Text::Narrow: return Conversion{narrow};
            case Text::Wide: return Conversion{wide};
            default: return {};
        }
    };
    if (arg.literal && a->str()) {
        // A literal has no representation yet. One character is a Char first.
        if (to == Text::Char || to == Text::WideChar) {
            if (utf16_literal(arg.text).size() != 1) return {};
            return Conversion{to == Text::Char ? None : Adapted};
        }
        if (array || to == Text::Short) return preferred(Adapted);
        if (to == Text::Pointer) return preferred(Rebuilt);
        return to == Text::Narrow ? Conversion{} : preferred(Narrowed);
    }
    if (a->str()) {
        if (array) return Conversion{Adapted};
        if (to == Text::Char || to == Text::WideChar) return {};
        if (from == Text::Short) return pick(None, None, Widened, Narrowed, Foreign);
        if (from == Text::Narrow) return pick(None, None, Untyped, None, Approximate);
        return pick(None, None, Narrowed, Rebuilt, None);
    }
    switch (from) {
        case Text::Char:
            if (to == Text::Array || (constant && array)) return Conversion{Rebuilt};
            if (constant && to == Text::Pointer) return Conversion{Adapted};
            if (constant && to == Text::WidePointer) return Conversion{Rebuilt};
            return pick(None, Adapted, Adapted, Rebuilt, Narrowed);
        case Text::WideChar:
            if (constant && array) return Conversion{Rebuilt};
            if (constant && to == Text::WidePointer) return Conversion{Adapted};
            if (constant && to == Text::Pointer) return Conversion{Rebuilt};
            return pick(Narrowed, None, Approximate, Narrowed, Adapted);
        case Text::Pointer: case Text::WidePointer: {
            if (to == Text::Char || to == Text::WideChar) return {};
            return from == Text::Pointer ? pick(None, None, Approximate, Rebuilt, Narrowed)
                                         : pick(None, None, Narrowed, Narrowed, Adapted);
        }
        default: {
            if (to == Text::Char || to == Text::WideChar) return {};
            bool wide = from == Text::WideArray;
            if (to == (wide ? Text::WidePointer : Text::Pointer))
                return a->low == 0 ? Fit(Conversion{Adapted}) : Fit();
            return wide ? pick(None, None, Narrowed, Narrowed, Adapted) : pick(None, None, Adapted, Rebuilt, Narrowed);
        }
    }
}

// Classes, interfaces and pointers. Each generation between a class and its
// ancestor counts like one number of a range.
static Fit fit_reference(Parser& p, const Expr& arg, Type* a, Type* t) {
    Compiler& c = p.c;
    const bool delphi = p.pos->mode.delphi;
    using enum Loss;
    bool raw = t == c.b.ptr;
    if (arg.type == c.b.nil) {
        if (raw) return Conversion{};
        if (text_kind(t) == Text::WidePointer) return Conversion{Rebuilt};
        if (delphi && (t->kind == Kind::Class || t->kind == Kind::ClassRef)) return Conversion{Rebuilt};
        bool empty = t->pointer() || t->kind == Kind::Proc || t->kind == Kind::Interface || t->kind == Kind::Dynamic;
        return empty ? Fit(Conversion{Adapted}) : Fit();
    }
    if (a == c.b.ptr) {
        if (delphi && t->kind == Kind::Proc && t->plain_code()) return Conversion{Adapted};
        if (delphi && (t->kind == Kind::Class || t->kind == Kind::ClassRef)) return Conversion{Rebuilt};
        if (t->kind == Kind::Dynamic) return Conversion{Adapted};
        if (t->kind != Kind::Pointer) return {};
        return Conversion{text_kind(t) == Text::WidePointer ? Rebuilt : Adapted};
    }
    if (a->kind == Kind::Interface) {
        if (raw) return Conversion{Foreign};
        u32 generations = 1;
        for (Type* parent = a->base; parent; parent = parent->base, ++generations)
            if (parent == t) return Conversion{Adapted, 0, generations};
        return {};
    }
    if (t->kind == Kind::Interface) {
        return a->kind == Kind::Class && implements(a, t, p.binding_limit) ? Fit(Conversion{Approximate}) : Fit();
    }
    bool meta = a->kind == Kind::ClassRef;
    if (meta || a->kind == Kind::Class) {
        if (raw) return Conversion{Foreign};
        if (t->kind != a->kind) return {};
        Type *source = meta ? a->base : a, *target = meta ? t->base : t;
        if (!meta && source->completed_at > p.binding_limit) return {};
        u32 generations = 1;
        for (Type* parent = source->base; parent; parent = parent->base, ++generations)
            if (parent == target) return Conversion{Adapted, meta ? 0u : generations};
        return {};
    }
    if (a->kind == Kind::Dynamic && raw && delphi) return Conversion{};
    if (a->kind == Kind::Pointer && raw) return Conversion{text_kind(a) == Text::None ? Adapted : Rebuilt};
    if (a->kind == Kind::Pointer && a->base && t->kind == Kind::Array && same_storage(a->base, t->base)) return Conversion{Adapted};
    if (a->kind == Kind::Array && t->kind == Kind::Pointer && a->low == 0 && same_storage(a->base, t->base))
        return Conversion{Adapted};
    return {};
}

// The preferred parameter for a Variant is the smallest number.
static Fit fit_boxed(const Type* t) {
    auto rank = [&]() -> int {
        switch (t->kind) {
            case Kind::Bool: return 1;
            case Kind::Enum: return 8;
            case Kind::Int: return t->bytes == 1 ? 1 : t->bytes == 2 ? 2 : t->bytes == 4 ? 3 : 9;
            case Kind::Float: return t->bytes == 4 ? 4 : 5;
            case Kind::String: return t->wide ? 6 : 7;
            case Kind::ShortString: return 8;
            case Kind::Char: return 9;
            case Kind::Interface: return t->raw_interface ? 0 : 10;
            case Kind::Dynamic: return 11;
            default: return 0;
        }
    }();
    return rank ? Fit(Conversion{Loss::Boxed, u128(rank)}) : Fit();
}

static Fit fit(Parser& p, const Expr& arg, Type* t, bool ref);

// The type itself, or a subrange stored like it with some of its values.
static bool part_of(const Type* part, const Type* t) {
    if (part == t) return true;
    if (!part->base || part->kind != t->kind || part->bytes != t->bytes) return false;
    if (part->kind != Kind::Char && (part->kind != Kind::Int || stored_unsigned(part) != stored_unsigned(t))) return false;
    return part->low >= t->low && part->high <= t->high;
}

// A variable of type Pointer and one of another pointer type share a layout.
static bool untyped_pointer(Compiler& c, const Type* a, const Type* t) {
    return a->kind == Kind::Pointer && t->kind == Kind::Pointer && (a == c.b.ptr || t == c.b.ptr);
}

// A bracketed list counts as one more kind of loss than the worst conversion
// of its elements. A dynamic array also has to be allocated.
static Fit fit_list(Parser& p, const Expr& arg, Type* t) {
    if (t->base == p.b.vararg) return Conversion{Loss::Widened};
    Loss worst = Loss::None;
    for (const Expr& item : arg.items) {
        Fit element = fit(p, item, t->base, false);
        if (!element) return {};
        worst = max(worst, item.type == p.b.nil ? min(element->loss, Loss::Adapted) : element->loss);
    }
    if (worst != Loss::None) worst = Loss(u8(max(worst, Loss::Adapted)) + 1);
    if (t->kind == Kind::Dynamic) worst = Loss(u8(max(worst, Loss::Adapted)) + 1);
    return worst == Loss::None ? Conversion{} : preferred(min(worst, Loss::Untyped));
}

// How well an argument suits a parameter. The order of all these conversions
// was measured with test programs on the reference compiler.
static Fit fit(Parser& p, const Expr& arg, Type* t, bool ref) {
    Compiler& c = p.c;
    using enum Loss;
    Type* a = argument_type(c, arg);
    const bool delphi = p.pos->mode.delphi;
    if (ref && !arg.writable_argument(t)) return {};
    // Delphi's long strings make a ShortString variable an open parameter.
    if (ref && delphi && a == t && a->kind == Kind::ShortString) return Conversion{None, 1};
    if (ref && a != t && part_of(a, t)) return Conversion{None, u128(u64(a->low) - u64(t->low)) + (u64(t->high) - u64(a->high))};
    if (t->kind == Kind::Proc && arg.sym && arg.sym->routine &&
        (arg.sym->routine->result->kind != Kind::Proc || callback_target(arg, t)))
        return callback_target(arg, t) ? Fit(Conversion{arg.untyped_address ? Adapted : Widened}) : Fit();
    if (arg.bare_routine()) {
        // The name of a function without arguments stands for its result.
        Overloads choices(arg);
        while (auto* s = choices.next())
            if (auto& params = s->routine->params; params.empty() || params[0].def)
                return fit(p, Expr(s->routine->result, {}), t, ref);
        return {};
    }
    if (t->kind == Kind::Proc && a->kind == Kind::Proc && (arg.closure || t->reference)) {
        if (!matching(t->params, a->params) || !same_storage(t->result, a->result)) return {};
        if (arg.closure) return t->of_object || t->nested ? Fit() : Fit(Conversion{Widened});
        if (a != t) return Conversion{a->reference ? Widened : Adapted};
    }
    if (a == t) return Conversion{};
    // The type under the name used in the program comes first.
    if (renamed(a, t)) return Conversion{None, 1};
    if (a->kind == Kind::Proc && t->kind != Kind::Proc && t->kind != Kind::Untyped && (t != c.b.ptr || delphi)) {
        if (!a->params.empty() && !a->params[0].def) return {};
        Fit value = fit(p, Expr(a->result, {}), t, ref);
        if (value && value->loss == None) value->loss = Widened;
        return value;
    }
    if (t->kind == Kind::Untyped)
        return arg.lvalue || a->str() || (arg.invoked && a != c.b.nothing) ? Fit(Conversion{Untyped}) : Fit();
    if (t->kind == Kind::Open || (t->kind == Kind::Dynamic && arg.array_constructor)) {
        if (a == c.b.set) return arg.array_constructor ? fit_list(p, arg, t) : Fit();
        if (arg.literal && a->str() && t->base->kind == Kind::Char && utf16_literal(arg.text).size() != 1) return preferred(Adapted);
        if (a->array() && same_storage(a->base, t->base)) return Conversion{a->kind == Kind::Dynamic ? Rebuilt : Widened};
        return same_storage(a, t->base) ? Fit(Conversion{Narrowed}) : Fit();
    }
    // Different names of one type, such as Double and Extended.
    if (same_storage(a, t)) return Conversion{a->real() || a->str() ? None : Widened};
    if (object_upcast(a, t)) {
        u32 generations = 1;
        for (Type* parent = a->base; parent && parent != t; parent = parent->base) ++generations;
        return Conversion{Adapted, ref ? 0 : generations};
    }
    if (!ref && a == c.b.variant) return fit_boxed(t);
    if (!ref && t == c.b.variant) return variant::from_value(p, arg) ? Fit(Conversion{Boxed}) : Fit();
    if (ref) return untyped_pointer(c, a, t) ? Fit(Conversion{Adapted}) : Fit();
    if ((a->kind == Kind::Int || a->real()) && (t->kind == Kind::Int || t->real())) return fit_number(a, t);
    if (Fit text = fit_text(arg, a, t)) return text;
    if (a->kind == Kind::Bool && t->kind == Kind::Bool)
        return Conversion{t->wide_bool() && t->bytes >= a->bytes ? Adapted : Narrowed};
    if (a->ordinal() && t->ordinal()) return compatible_ordinal(a, t) ? Fit(Conversion{Adapted}) : Fit();
    if (a->kind == Kind::Set && t->kind == Kind::Set) {
        Type* element = a == c.b.set ? arg.set_element : a->base;
        return !element || compatible_ordinal(t->base, element) ? Fit(Conversion{Adapted}) : Fit();
    }
    if (a->kind == Kind::Proc) return t == c.b.ptr ? Fit(Conversion{Adapted}) : Fit();
    return fit_reference(p, arg, a, t);
}

static String spelling(Symbol* sym) {
    if (sym->routine && !sym->routine->operation.empty()) return "operator " + sym->routine->operation;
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

// A subrange and the type that stores it count as the same parameter type, so
// a routine declared after one for part of its range is never chosen.
static bool by_value(Pass pass) { return pass == Pass::Value || pass == Pass::Const; }
static bool covers(const Symbol* one, const Symbol* two) {
    const Vec<Param>&earlier = one->routine->params, &later = two->routine->params;
    // The search starts in the nearest scope, which was declared last.
    if ((one->declared_at < two->declared_at) != (one->scope == two->scope) || earlier.size() != later.size()) return false;
    bool part = false;
    for (usize i = 0; i < earlier.size(); ++i) {
        if (by_value(earlier[i].pass) != by_value(later[i].pass) || !part_of(earlier[i].type, later[i].type)) return false;
        part |= earlier[i].type != later[i].type;
    }
    return part;
}

static Routine* find_operator(Parser& p, At at, StringView operation, const Vec<Expr>& args,
                              Type* target, bool probe);

static Routine* resolve(Parser& p, const Expr& callee, const Vec<Expr>& args, At at, bool probe = false) {
    Compiler& c = p.c;
    Symbol* sym = callee.sym;
    if (callee.bound_routine) return sym->routine;
    Routine* found = nullptr;
    Routine* tie = nullptr;
    Score best;
    Overloads choices(callee);
    const bool multiple = choices.multiple();
    // A unit's overload group belongs to the interface if it first
    // declared the name, even when the implementation adds more choices.
    bool operation = !sym->routine->operation.empty();
    bool method = sym->routine->owner && !operation;
    // Each specialization has its own scope. For overloading it belongs to
    // the scope of its declaration.
    auto home = [](Symbol* item) {
        auto* instance = item->routine->instance;
        return instance ? instance->declaration->scope : item->scope;
    };
    Scope* nearest = method ? nullptr : home(sym);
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
    bool parts = false;
    if (multiple) {
        Overloads all(callee);
        while (auto* item = all.next())
            for (const Param& param : item->routine->params)
                parts |= param.type->base && (param.type->kind == Kind::Int || param.type->kind == Kind::Char);
    }
    while (auto* item = choices.next()) {
        if (!accepts(item)) continue;
        Routine* r = item->routine;
        auto& params = r->params;
        if (!multiple) return r;
        // The nearest class is the first with a visible candidate of the
        // right arity. Suppress redeclarations only after both checks.
        if (!nearest) nearest = home(item);
        if (method && home(item) != nearest) {
            Overloads earlier(callee);
            bool hidden = false;
            while (auto* x = earlier.next()) {
                if (x == item) break;
                if (accepts(x) && same_call_signature(params, x->routine->params)) { hidden = true; break; }
            }
            if (hidden) continue;
        }
        if (parts) {
            Overloads others(callee);
            bool hidden = false;
            while (auto* x = others.next()) hidden |= x != item && accepts(x) && covers(x, item);
            if (hidden) continue;
        }
        Score score;
        bool valid = true;
        for (usize i = 0; i < min(args.size(), params.size()); ++i) {
            auto& param = params[i];
            bool ref = param.pass == Pass::Var || param.pass == Pass::Out;
            Fit fits = fit(p, args[i], param.type, ref);
            // Probe a single implicit conversion without binding a call or
            // reporting failures in discarded candidates. A conversion's
            // own argument must be accepted without another user conversion.
            if (!fits && !ref && !probe &&
                p.overloadable(param.type, args[i].type) &&
                r->operation != ":=" && r->operation != "explicit" &&
                find_operator(p, at, ":=", {args[i]}, param.type, true))
                fits = Conversion{Loss::Custom};
            if (!fits) { valid = false; break; }
            score.add(*fits);
        }
        if (!valid) continue;
        // FPC adds one unit of ordinal distance outside the scope that
        // supplied the name. An outer value parameter can still win when
        // a nearer var parameter cannot accept the actual.
        if (!operation && (method || callee.candidates) && home(item) != nearest) ++score.distance;
        int how = found ? score.compare(best) : -1;
        if (how < 0) {
            best = score;
            found = r;
            tie = nullptr;
        } else if (!how) tie = r;
    }
    if (tie && probe) return nullptr;
    if (tie) error(*at, "ambiguous call to '" + spelling(sym) + "' matches " + parameters(found) + " and " +
                   parameters(tie), tie->at, "matching overload declared here");
    return found;
}

static Actual bind(Parser& p, Expr& e, const Param* param) {
    if (!param) return {e, e.type, Pass::Value, Actual::Value};
    Type* t = param->type;
    Pass pass = param->pass;
    bool ref = pass == Pass::Var || pass == Pass::Out;
    At at = e.origin ? e.origin : p.pos;
    if (ref && !e.writable_argument(t))
        error(*at, "expected a writable variable for '" + param->name + "'", param->at, "parameter declared here");
    if (pass == Pass::Var) p.access(e, Access::Address);
    if (pass == Pass::Out) p.access(e, Access::Write);
    if (t->kind == Kind::Untyped) {
        if (!e.lvalue && !e.is_type) {
            // Plain text literals supply their bytes. An ordinary function
            // result supplies the cell, even when it holds a string handle.
            if (e.type->str() && e.literal && !e.typed_text) return {e, t, pass, Actual::TextData};
            if (e.type->str() || (e.invoked && e.type != p.b.nothing)) return {e, t, pass, Actual::Temporary};
        }
        if (!e.lvalue) error(*at, "expected a variable for untyped parameter '" + param->name + "'",
                             param->at, "parameter declared here");
        return {e, t, pass, Actual::Address};
    }
    if (t->kind == Kind::Open) {
        if (e.is_type) error(*at, "an open array requires a value");
        if (e.array_constructor) {
            for (auto& item : e.items) {
                item = p.convert(std::move(item), t->base);
                e.demand.score |= item.demand.score;
                e.effect |= item.effect;
            }
            return {e, t, pass, Actual::Elements};
        }
        if (e.literal && e.type->str() && t->base->kind == Kind::Char && utf16_literal(e.text).size() != 1) {
            Expr text = std::move(e);
            e = Expr(t, {});
            e.origin = at;
            auto add = [&](i64 ch) { e.items.push_back(ordinal_value(t->base, ch, false)); };
            if (t->base->wide) for (char16_t ch : utf16_literal(text.text)) add(ch);
            else for (char ch : text.text) add(u8(ch));
            return {e, t, pass, Actual::Elements};
        }
        if (same_storage(argument_type(p.c, e), t->base)) {
            if (e.lvalue) return {e, t, pass, Actual::Element};
            // A computed singleton needs a real cell for the callee.
            Expr item = p.convert(std::move(e), t->base);
            e = Expr(t, {});
            e.effect = item.effect;
            e.demand = item.demand;
            e.origin = at;
            e.items.push_back(std::move(item));
            return {e, t, pass, Actual::Elements};
        }
        if (!e.type->array() || !same_storage(e.type->base, t->base))
            error(*at, "expected an open array of '" + display_type(t->base) + "'", param->at, "parameter declared here");
        if (e.slice) return {e, t, pass, Actual::Slice};
        return {e, t, pass, e.type->kind == Kind::Dynamic ? Actual::Dynamic : Actual::Array};
    }
    if (ref) {
        if (same_storage(e.type, t) || (e.type->cpp == t->cpp && renamed(e.type, t)) || (t->object_type && object_upcast(e.type, t)))
            return {e, t, pass, Actual::Variable};
        if (e.type->kind == Kind::Untyped || untyped_pointer(p.c, e.type, t) || part_of(e.type, t) || renamed(e.type, t)) return {e, t, pass, Actual::Reinterpret};
        error(*at, "wrong variable type for '" + param->name + "', expected '" + display_type(t) +
              "' but got '" + display_type(e.type) + "'", param->at, "parameter declared here");
    }
    u32 plan = e.prepared_call;
    e = p.convert(p.hold(std::move(e)), t);
    e.prepared_call = plan;
    return {e, t, pass, Actual::Value};
}

static Routine* find_operator(Parser& p, At at, StringView operation, const Vec<Expr>& args,
                              Type* target, bool probe) {
    Vec<Symbol*> candidates;
    Vec<Symbol*> lexical;
    Vec<Type*> owners;
    Symbol* hidden = nullptr;
    String name = "$operator" + String(operation);
    if (auto* first = p.scope->lookup(name, p.binding_limit, &lexical)) {
        if (lexical.empty())
            for (auto* s = first; s; s = s->overload) lexical.push_back(s);
        for (auto* s : lexical) {
            if (s->declared_at > p.binding_limit || (target && !same_storage(s->routine->result, target))) continue;
            if (p.scope->accessible(s, nullptr)) candidates.push_back(s);
        }
    }
    auto collect = [&](Type* owner) {
        if (!owner || owner->kind != Kind::Record || !owner->members) return;
        for (auto* prior : owners) if (prior == owner) return;
        owners.push_back(owner);
        for (auto* s = owner->members->local(name, p.binding_limit); s; s = s->overload) {
            if (s->declared_at > p.binding_limit || (target && !same_storage(s->routine->result, target))) continue;
            bool duplicate = false;
            for (auto* prior : candidates) duplicate |= prior == s;
            if (duplicate) continue;
            if (p.scope->accessible(s, owner)) candidates.push_back(s);
            else hidden = s;
        }
    };
    for (const Expr& arg : args) {
        if (arg.is_type) return {};
        collect(arg.type);
    }
    collect(target);
    if (candidates.empty()) {
        if (hidden && !probe) p.scope->require_access(hidden, at);
        return {};
    }
    Expr callee(candidates.front()->type, candidates.front()->cpp);
    callee.origin = at;
    callee.sym = candidates.front();
    callee.candidates = &candidates;
    return resolve(p, callee, args, at, probe);
}

} // namespace calls

Optional<Expr> Parser::operator_call(At at, StringView operation, Vec<Expr> args, Type* target) {
    auto* r = calls::find_operator(*this, at, operation, args, target, false);
    if (!r) return {};
    Expr callee(r->result, r->cpp);
    callee.origin = at;
    callee.sym = r->sym;
    callee.bound_routine = true;
    return call(std::move(callee), std::move(args));
}

Shared<const Projection> Projection::offset(Type* ptr, String index, bool subtract, bool index_first) const {
    auto plan = std::make_shared<Projection>(*this);
    plan->offsets.push_back({ptr, std::move(index), subtract, index_first});
    return plan;
}

String Projection::capture(Parser& p, String& prefix, const String& held) const {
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

String Projection::project(Parser& p, Type* pointer) const {
    // A statement expression ends before its consumer. Carry the allocation
    // out alongside the address when the offset needs ordered evaluation.
    String prefix, held = p.fresh();
    String ptr = capture(p, prefix, held);
    String pair = "PsProjected<" + owner->cpp + ">{std::move(" + held + ")," + ptr + "}";
    return "((" + pointer->cpp + ")" + p.sequenced(prefix, pair) + ".address)";
}

Expr Parser::project(Expr e, Vec<Expr> operands, Vec<String> names) {
    auto plan = std::make_shared<Projection>();
    plan->operands = std::move(operands);
    plan->names = std::move(names);
    plan->code = e.code;
    plan->write = e.write;
    auto inline_view = [&](String code, bool write) {
        if (code.empty()) return code;
        String values, bindings;
        for (usize i = 0; i < plan->operands.size(); ++i) {
            const Expr& operand = plan->operands[i];
            const String& value = write ? operand.target() : operand.code;
            if (i) values += ",";
            // Deduce cv-qualification without spelling the expression twice.
            // Braced initialization fixes the order of the saved operands.
            values += "ps_operand<" + String(operand.lvalue ? "true" : "false") + ">(" + value + ")";
            bindings += "auto&& " + plan->names[i] + "=ps_view." + (i ? "second" : "first") + ".value;";
        }
        return "ps_project(PsOperands{" + values + "},[](auto& ps_view)->decltype(auto){" + bindings +
            "return (" + code + ");}).get()";
    };
    e.code = inline_view(e.code, false);
    e.write = inline_view(e.write, true);
    e.borrow = std::move(plan);
    return e;
}

String Parser::capture(String& prefix, const Expr& e, Type* t, const String& value, bool ref) {
    String temp = fresh();
    if (e.borrow && e.borrow->access == Projection::Access::Expression) {
        const auto& plan = *e.borrow;
        bool write = !e.write.empty() && value == e.write;
        String code = write ? plan.write : plan.code;
        for (usize i = 0; i < plan.operands.size(); ++i) {
            const Expr& base = plan.operands[i];
            String held = capture(prefix, base, base.type, write ? base.target() : base.code, base.lvalue);
            prefix += "auto&& " + plan.names[i] + "=(" + held + ");";
        }
        prefix += String(ref ? "auto&& " : "auto ") + temp + "=(" + code + ");";
        return temp;
    }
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

String nested_frame(Routine* caller, Routine* target, At at) {
    if (caller == target->parent) return caller->cpp + "_env";
    // Siblings (including mutually recursive routines) are methods on the
    // same frame. Only calls further out need explicit links between frames.
    String path;
    for (auto* r = caller; ; r = r->parent) {
        if (!r || !r->parent) error(*at, "nested routine is outside its enclosing scope");
        // A closure can outlive the frame that owns the routine.
        if (r->anonymous) error(*at, "an anonymous routine cannot use a nested routine of its enclosing routine");
        if (r->parent == target->parent) return path.empty() ? "(*this)" : path;
        r->parent->needs_parent = true;
        path += path.empty() ? "ps_parent" : ".ps_parent";
    }
}

Expr Parser::call(Expr callee, Vec<Expr> args) {
    Symbol* s = callee.sym;
    At call_at = callee.origin ? callee.origin : pos;
    const bool delphi = call_at->mode.delphi_order;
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
    for (Expr& arg : args)
        if (arg.is_type && arg.type->kind == Kind::Interface) arg = c.interface_value(arg.type, arg.origin ? arg.origin : call_at);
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
    // Only an inline routine that precedes this one has been expanded yet.
    if (delphi && r && !r->nested && r->body && r->saves_selector() && r->order < c.current_order)
        c.groups->prepare(r);
    bool selector = r && (r->saved_selector ||
        (unit && unit->builtin && unit->name == "math" && (r->name == "min" || r->name == "max")));
    unsigned reserved = r && r->owner && !r->is_static ? (r->constructor ? 2 : 1) : 0;
    bool bound = !r && (callee.type->of_object || callee.type->nested);
    if (bound) reserved = 1;
    Vec<Argument> info;
    Vec<calls::Actual> actual;
    actual.reserve(args.size());
    info.reserve(args.size());
    Vec<String> actuals(args.size());
    bool effects = callee.effect;
    usize prepared = 0;
    for (usize i = 0; i < args.size(); ++i) {
        Expr& e = args[i];
        Type* t = i < params.size() ? params[i].type : e.type;
        if (t->kind != Kind::Proc && t->kind != Kind::Untyped && !e.is_type &&
            (e.bare_routine() || e.type->kind == Kind::Proc) && !passes_address(e, b.ptr, t, call_at->mode.delphi)) e = call(std::move(e), {});
        if (delphi && e.prepared_call) {
            prepared = i + 1;
            auto& plan = prepared_calls[e.prepared_call - 1];
            e.code = std::move(plan.value);
            e.demand = plan.demand;
        }
        auto pass = i < params.size() ? params[i].pass : Pass::Value;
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
        effects |= e.effect;
        actual.push_back(calls::bind(*this, e, i < params.size() ? &params[i] : nullptr));
        if (actual.back().open()) demand = e.slice ? e.items[0].demand : e.demand;
        info.push_back({demand, reg, real});
        effects |= e.effect;
    }

    // Expand saved inline results in declaration order before planning
    // register or stack arguments. For a nested call only its preparations
    // move here. Its own invocation still competes with the other arguments.
    auto early = [&](usize i) {
        return i < prepared && ((args[i].prepared_call && info[i].demand.selector) ||
            (i + 1 < prepared && info[i].demand.calllike));
    };
    String before;
    for (usize i = 0; i < prepared; ++i) {
        if (actual[i].managed_out()) continue;
        if (args[i].prepared_call) before += prepared_calls[args[i].prepared_call - 1].prefix;
        if (!early(i) || (args[i].prepared_call && info[i].demand.selector)) continue;
        actuals[i] = actual[i].lower(*this, &before);
        info[i].demand.score = 0;
    }

    // Preserve Pascal evaluation order explicitly while keeping references
    // bound to the original storage, including unaligned and aliased values.
    String prefix, finalize;
    Vec<String> saved, output_locations;
    bool receiver = delphi && r && reserved && !callee.receiver.empty() &&
        callee.receiver != "ps_self" && !r->constructor;
    bool sequence = effects && (args.size() > 1 ||
        (!args.empty() && (!r || receiver || (delphi && actual[0].split_bound()))));
    // Ordinarily the caller finalizes each managed out argument before
    // evaluating ordinary arguments. Delphi scheduling captures addresses
    // alongside the other arguments first, then clears in declaration order.
    // Keep both phases inside this call, even when it is itself an argument.
    for (usize i = 0; i < args.size(); ++i) {
        if (!actual[i].managed_out()) continue;
        Type* t = params[i].type;
        bool untyped = t->kind == Kind::Untyped;
        String temp = fresh("ps_out");
        String bind;
        String place = untyped ? capture(bind, args[i], args[i].type, args[i].target(), true)
                               : actual[i].lower(*this, &bind);
        bind += String(actual[i].open() ? "auto " : "auto& ") + temp + "=(" + place + ");";
        if (sequence && delphi) {
            if (output_locations.empty()) output_locations.resize(args.size());
            output_locations[i] = std::move(bind);
            finalize += temp + ".ps_clear();";
        } else prefix += bind + temp + ".ps_clear();";
        actuals[i] = untyped ? "(void*)&" + temp : temp;
    }
    if (sequence) {
        const bool scheduled = delphi && !pascal;
        if (selector && delphi) saved.resize(args.size());
        Vec<String> lengths(args.size());
        auto steps = calls::schedule(actual, info, callee, reserved, receiver, !r, scheduled, cdecl);
        if (scheduled) {
            for (usize i = 0; i < actual.size(); ++i) {
                if (actual[i].split_bound()) lengths[i] = fresh("len");
                // Array-valued calls materialize a result slot before the
                // address and high bound enter the normal argument queue.
                if (actual[i].array_result() && actuals[i].empty() && !early(i)) {
                    usize start = prefix.size();
                    actuals[i] = actual[i].lower(*this, &prefix);
                    if (!saved.empty()) saved[i] += prefix.substr(start);
                }
            }
        }
        for (usize n = 0; n < steps.size(); ++n) {
            auto step = steps[n];
            usize i = step.index;
            if (step.part == calls::Step::Receiver) {
                if (n + 1 != steps.size()) {
                    String temp = fresh("self");
                    if (callee.receiver_value) {
                        const Expr& base = *callee.receiver_value;
                        callee.receiver = capture(prefix, base, base.type, base.code, base.lvalue);
                    } else {
                        prefix += String(r->owner->record_receiver() ? "auto&& " : "auto ") + temp +
                            "=(" + callee.receiver + ");";
                        callee.receiver = temp;
                    }
                }
                continue;
            }
            if (step.part == calls::Step::Target) {
                // Evaluate a field's base now but use the pointer held in
                // that field at call time. Indexed targets save the value.
                bool field = callee.sym && callee.sym->role == Role::Field;
                callee.code = capture(prefix, callee, callee.type, callee.code, field);
                continue;
            }
            if (actual[i].managed_out()) {
                if (!output_locations.empty()) {
                    if (!saved.empty()) saved[i] += output_locations[i];
                    prefix += output_locations[i];
                    output_locations[i].clear(); // the hidden array bound shares this view
                }
                continue;
            }
            if (early(i) || args[i].constant || args[i].literal || args[i].is_type) continue;
            usize start = prefix.size();
            if (step.part == calls::Step::Bound) {
                if (lengths[i].empty()) continue;
                prefix += "auto " + lengths[i] + "=(" + actual[i].bound_value() + ");";
            } else if (actuals[i].empty()) actuals[i] = actual[i].lower(*this, &prefix, lengths[i]);
            if (!saved.empty()) saved[i] += prefix.substr(start);
        }
    }
    for (usize i = 0; i < actual.size(); ++i) {
        if (!actuals[i].empty()) continue;
        actuals[i] = actual[i].lower(*this);
        if (calls::overwritten(actual, i)) actuals[i] = actual[i].formal->cpp + "(" + actuals[i] + ")";
    }
    Type* ret = r ? r->result : callee.type->result;
    c.reference(r);
    String code;
    if (r && r->owner) {
        if (r->constructor && callee.owner && callee.owner->kind == Kind::ClassRef && !callee.inherited)
            ret = callee.owner->base;
        else if (r->constructor && !callee.inherited && !r->owner->object_type && callee.owner->kind == Kind::Record &&
                 callee.receiver != "(*ps_self)") ret = callee.owner;
        code = emit_call(r, callee, actuals);
    } else {
        String name = r ? r->cpp : "(" + callee.code + ")";
        if (r && r->nested && !r->external) name = nested_frame(proc, r, call_at) + "." + name;
        if (name == "ps_power" || name == "ps_intpower" || name == "ps_acos" || name == "ps_asin" ||
            name == "ps_acos_single" || name == "ps_asin_single") {
            bool pc24_math = call_at->mode.pc24;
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
    if (r && r->io_check && call_at->mode.io_check) code = "(" + code + ",ps_io_check())";
    prefix += finalize;
    u32 plan = 0;
    if (delphi && selector) {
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
    e.interface_result = ret->kind == Kind::Interface && !ret->raw_interface;
    e.runtime_call = r && r->external && !effects && unit && unit->builtin && r->cpp.starts_with("ps_") &&
        std::ranges::none_of(params, [](const Param& p) {
            return p.pass == Pass::Var || p.pass == Pass::Out || p.type->kind == Kind::Pointer || p.type->kind == Kind::Proc;
        });
    // The address and high bound also contribute to the pressure of this
    // call when it is itself a subexpression of another ordered operation.
    if (delphi) for (const auto& a : actual) if (a.open()) info.push_back({a.bound_demand()});
    e.demand = call_demand(info, reserved, cdecl || pascal, r ? 0 : callee.demand.score, bound);
    if (r && reserved) e.demand.score |= callee.demand.score;
    e.demand.extended = ret->extended;
    e.demand.calllike = true;
    e.demand.selector = selector;
    if (plan && !selector) prepared_calls[plan - 1].demand = e.demand;
    return e;
}

} // namespace Ftl::Pascal
