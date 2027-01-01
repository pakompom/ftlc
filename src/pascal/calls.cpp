// MIT License, see LICENSE
#include "pascal/arguments.h"
#include "pascal/groups.h"
#include "pascal/variants.h"

namespace Ftl::Pascal {

namespace calls {

// Order conversions by increasing cost, based on reference compiler tests.
enum class Loss : u8 {
    None,
    Widened,     // wider numeric range
    Adapted,     // compatible view or integer to Currency
    Rebuilt,     // e.g. Char to string or Currency to Double
    Narrowed,    // smaller range
    Approximate, // e.g. integer to Double or narrow to wide string
    Foreign,     // e.g. class to Pointer
    Untyped,     // untyped parameter or string to ShortString
    Boxed,       // to or from a Variant
    Custom       // user-defined assignment operator
};

struct Conversion {
    Loss loss = Loss::None;
    u128 distance = 0; // cost within a conversion class
    u32 ties = 0;      // final tie-breaker, e.g. signedness
    bool preferred = false; // literal and list preferences take priority over distance
};
static Conversion preferred(Loss loss) { return {loss, 0, 0, true}; }
using Fit = Optional<Conversion>; // empty if the argument cannot be passed

// Pack one count per byte. Compare the most expensive conversions first.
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

// Subranges use signed storage when all values fit.
static bool stored_unsigned(const Type* t) { return t->uns && (!t->base || u64(t->high) >> (8 * t->bytes - 1)); }

// Prefer the smallest enclosing integer range, then matching signedness.
// For real types, widening costs 1 and narrowing costs 16.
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

enum class Text : u8 { None, Char, WideChar, Short, Narrow, Wide, Pointer, WidePointer, Array, WideArray };
static Text text_kind(const Type* t) {
    if (t->kind == Kind::Char) return t->wide ? Text::WideChar : Text::Char;
    if (t->kind == Kind::ShortString) return Text::Short;
    if (t->kind == Kind::String) return t->wide ? Text::Wide : Text::Narrow;
    if (!t->characters()) return Text::None;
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
    // An untyped literal can match any byte string. For a typed value,
    // prefer preserving the bytes to converting the code page.
    if (from == Text::Narrow && to == Text::Narrow && a->code_page != t->code_page &&
        (!arg.literal || arg.typed_text))
        return Conversion{None, t->code_page == cp_none ? 1u : 2u};
    if (arg.literal && a->str() && !a->wide) {
        // Prefer Char over WideChar for single-character literals.
        if (to == Text::Char || to == Text::WideChar) {
            if (arg.text.size() != 1) return {};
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

// Class conversions cost one unit per inheritance level.
static Fit fit_reference(Parser& p, const Expr& arg, Type* a, Type* t) {
    Compiler& c = p.c;
    const bool delphi = p.pos->mode.delphi;
    using enum Loss;
    bool raw = t == c.b.ptr;
    if (c.b.objc_conversion(a, t)) return Conversion{Adapted};
    if (arg.type == c.b.nil) {
        if (raw) return Conversion{};
        if (text_kind(t) == Text::WidePointer) return Conversion{Rebuilt};
        if (delphi && (t->kind == Kind::Class || t->kind == Kind::ClassRef)) return Conversion{Rebuilt};
        bool empty = t->pointer() || t->kind == Kind::Proc || t->kind == Kind::Interface || t->kind == Kind::Dynamic;
        return empty ? Fit(Conversion{Adapted}) : Fit();
    }
    if (a == c.b.ptr) {
        if (p.pos->mode.pointer_to_procvar && t->kind == Kind::Proc && t->plain_code()) return Conversion{Adapted};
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

// Lower nonzero ranks are better matches for a Variant.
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

// A subrange must fit the parameter range and use the same storage.
static bool part_of(const Type* part, const Type* t) {
    if (part == t) return true;
    if (!part->base || part->kind != t->kind || part->bytes != t->bytes) return false;
    if (part->kind != Kind::Char && (part->kind != Kind::Int || stored_unsigned(part) != stored_unsigned(t))) return false;
    return part->low >= t->low && part->high <= t->high;
}

static bool aliasable(Parser& p, const Type* a, const Type* t) {
    if (a->kind != t->kind) return false;
    if (a->kind == Kind::Pointer) return a == p.b.ptr || t == p.b.ptr;
    // With {$V-} the caller supplies the storage for a var short string.
    // The callee still sees its declared capacity, even for shorter buffers.
    return a->kind == Kind::ShortString && !p.pos->mode.var_string_checks;
}

// Penalize lists that require element conversions or dynamic allocation.
static Fit fit_list(Parser& p, const Expr& arg, Type* t) {
    if (t->base == p.b.vararg) return Conversion{Loss::Widened};
    Loss worst = Loss::None;
    for (const Expr& item : arg.rest->items) {
        Fit element = fit(p, item, t->base, false);
        if (!element) return {};
        worst = max(worst, item.type == p.b.nil ? min(element->loss, Loss::Adapted) : element->loss);
    }
    if (worst != Loss::None) worst = Loss(u8(max(worst, Loss::Adapted)) + 1);
    if (t->kind == Kind::Dynamic) worst = Loss(u8(max(worst, Loss::Adapted)) + 1);
    return worst == Loss::None ? Conversion{} : preferred(min(worst, Loss::Untyped));
}

static Fit fit(Parser& p, const Expr& arg, Type* t, bool ref) {
    Compiler& c = p.c;
    using enum Loss;
    Type* a = argument_type(c, arg);
    const bool delphi = p.pos->mode.delphi;
    if (ref && !arg.writable_argument(t)) return {};
    // Delphi treats a var ShortString parameter as an open string.
    if (ref && delphi && a == t && a->kind == Kind::ShortString) return Conversion{None, 1};
    if (ref && a != t && part_of(a, t)) return Conversion{None, u128(u64(a->low) - u64(t->low)) + (u64(t->high) - u64(a->high))};
    if (t->kind == Kind::Proc && arg.sym && arg.sym->routine) {
        // Prefer a direct callback over wrapping it in a function reference.
        if (callback_target(arg, t))
            return Conversion{arg.untyped_address ? Adapted : Widened, t->reference ? 1u : 0u};
        if (arg.sym->routine->result->kind != Kind::Proc) return {};
    }
    if (arg.bare_routine()) {
        // Try the result type of an implicit zero-argument call.
        Overloads choices(arg);
        while (auto* s = choices.next())
            if (auto& params = s->routine->params; params.empty() || params[0].def)
                return fit(p, Expr(s->routine->result, Code()), t, ref);
        return {};
    }
    if (t->kind == Kind::Proc && a->kind == Kind::Proc && (arg.closure || t->reference)) {
        if (!matching(t->params, a->params) || !same_storage(t->result, a->result)) return {};
        if (arg.closure) {
            if (procedure_abi(t->convention) != procedure_abi(a->convention)) return {};
            if (!t->reference && !arg.closure->outer.empty()) return {};
            // A captureless routine can also supply a nil receiver or frame.
            return Conversion{Widened, t->nested ? 3u : t->reference ? 2u : t->of_object ? 1u : 0u};
        }
        if (a != t) return Conversion{a->reference ? Widened : Adapted};
    }
    if (a == t) return Conversion{};
    // Prefer an exact match over a distinct type declared with "type T".
    if (renamed(a, t)) return Conversion{None, 1};
    if (a->kind == Kind::Proc && t->kind != Kind::Proc && t->kind != Kind::Untyped && (t != c.b.ptr || p.pos->mode.classic_procvars)) {
        if (!a->params.empty() && !a->params[0].def) return {};
        Fit value = fit(p, Expr(a->result, Code()), t, ref);
        if (value && value->loss == None) value->loss = Widened;
        return value;
    }
    if (t->kind == Kind::Untyped)
        return arg.lvalue || a->str() || (arg.invoked && a != c.b.nothing) ? Fit(Conversion{Untyped}) : Fit();
    if (t->kind == Kind::Open || (t->kind == Kind::Dynamic && arg.array_constructor)) {
        if (a == c.b.set) return arg.array_constructor ? fit_list(p, arg, t) : Fit();
        if (arg.literal && a->str() && t->base->kind == Kind::Char && utf16_literal(arg.text).size() != 1) return preferred(Adapted);
        if (a->array() && !a->packed && compatible_elements(a->base, t->base, !delphi)) return Conversion{a->kind == Kind::Dynamic ? Rebuilt : Widened};
        return same_storage(a, t->base, !delphi) ? Fit(Conversion{Narrowed}) : Fit();
    }
    // Equivalent representations include Double and Extended.
    if (same_storage(a, t, !delphi)) return Conversion{a->real() || a->str() ? None : Widened};
    if (object_upcast(a, t)) {
        u32 generations = 1;
        for (Type* parent = a->base; parent && parent != t; parent = parent->base) ++generations;
        return Conversion{Adapted, ref ? 0 : generations};
    }
    if (!ref && a == c.b.variant) return fit_boxed(t);
    if (!ref && t == c.b.variant) return variant::from_value(p, arg) ? Fit(Conversion{Boxed}) : Fit();
    if (ref && t == c.b.binary_file && a->kind == Kind::BinaryFile) return Conversion{Adapted};
    if (ref) return aliasable(p, a, t) ? Fit(Conversion{Adapted}) : Fit();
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

static bool by_value(Pass pass) { return pass == Pass::Value || pass == Pass::Const; }
// An earlier subrange overload hides the corresponding full-range overload.
static bool covers(const Symbol* one, const Symbol* two) {
    const Vec<Param>&earlier = one->routine->params, &later = two->routine->params;
    // Prefer earlier declarations in the same scope and nearer ones otherwise.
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
    bool operation = !sym->routine->operation.empty();
    bool method = sym->routine->owner && !operation;
    // Rank specializations in the scope of the generic declaration.
    auto home = [](Symbol* item) {
        auto* instance = item->routine->instance;
        return instance ? instance->declaration->scope : item->scope;
    };
    Scope* nearest = method ? nullptr : home(sym);
    // An exported overload group belongs to the interface even if the
    // implementation adds overloads.
    if (!method && callee.candidates) {
        Module* unit = nearest->module;
        if (unit && nearest == unit->impl && unit->exports->local(sym->name, p.binding_limit))
            nearest = unit->exports;
    }
    auto accepts = [&](Symbol* item) {
        Type* accessor = callee.indexed_accessor ? callee.owner : nullptr;
        if (item != sym && !p.scope->accessible(item, callee.owner, accessor)) return false;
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
        // Check visibility and arity before hiding inherited methods.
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
            // Probe silently. User-defined conversions cannot be chained.
            if (!fits && !ref && !probe &&
                p.overloadable(":=", param.type, args[i].type) &&
                r->operation != ":=" && r->operation != "explicit" &&
                find_operator(p, at, ":=", {args[i]}, param.type, true))
                fits = Conversion{Loss::Custom};
            if (!fits) { valid = false; break; }
            score.add(*fits);
        }
        if (!valid) continue;
        // FPC adds one unit of distance for candidates outside the nearest scope.
        if ((!operation || !r->owner) && (method || callee.candidates) && home(item) != nearest) ++score.distance;
        int how = found ? score.compare(best) : -1;
        // A record's operator wins over an equally good global overload.
        if (!how && operation && bool(r->owner) != bool(found->owner)) how = r->owner ? -1 : 1;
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

// The callee can save the address of a variable passed by reference.
// A const string or interface shares only the data behind its handle.
static bool shares(const Param& p) {
    Kind k = p.type->kind;
    return p.pass != Pass::Value && (p.pass != Pass::Const || k == Kind::Record || k == Kind::Array ||
        k == Kind::Open || k == Kind::ShortString || k == Kind::Set || k == Kind::Variant || k == Kind::Untyped);
}

// The call can return a pointer into an argument.
static void keep_argument(Parser& p, Expr& e, At at) {
    if (e.array_constructor) for (Expr& item : e.rest.edit().items) keep_argument(p, item, at);
    Kind k = e.type->kind;
    if (!e.code || e.is_type || e.is_constant()) return;
    if (e.type->str() || k == Kind::Record || k == Kind::Array || k == Kind::Dynamic || k == Kind::Variant)
        p.keep(e, at);
}

static Actual bind(Parser& p, Expr& e, const Param* param) {
    if (!param) {
        // C variadic arguments have no formal type to trigger decay to a pointer.
        if (e.type->str()) e = p.convert(std::move(e), p.b.pchar);
        else if (character_array(e.type)) {
            Type* ptr = e.type->base->wide ? p.b.pwide : p.b.pchar;
            e = p.convert(std::move(e), ptr);
        }
        return {e, e.type, Pass::Value, Actual::Value};
    }
    Type* t = param->type;
    Pass pass = param->pass;
    bool ref = pass == Pass::Var || pass == Pass::Out;
    At at = e.origin ? e.origin : p.pos;
    if (ref && !e.writable_argument(t))
        error(*at, "expected a writable variable for '" + param->name + "'", param->at, "parameter declared here");
    if (pass == Pass::Var) p.access(e, Access::Address);
    if (pass == Pass::Out) p.access(e, Access::Write);
    if (e.code && e.code->facts & Fact::Stored && shares(*param)) cpp::expose(e.code);
    if (t->kind == Kind::Untyped) {
        if (!e.lvalue && !e.is_type) {
            // Pass literal bytes directly. Function results require storage,
            // even for string handles.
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
            p.convert_elements(e, t->base);
            return {e, t, pass, Actual::Elements};
        }
        if (e.literal && e.type->str() && t->base->kind == Kind::Char && utf16_literal(e.text).size() != 1) {
            Expr text = std::move(e);
            e = Expr(t, Code());
            e.origin = at;
            auto add = [&](i64 ch) { e.rest.edit().items.push_back(ordinal_value(t->base, ch, false)); };
            if (t->base->wide) for (char16_t ch : utf16_literal(text.text)) add(ch);
            else for (char ch : text.text) add(u8(ch));
            return {e, t, pass, Actual::Elements};
        }
        if (same_storage(argument_type(p.c, e), t->base, !p.pos->mode.delphi)) {
            if (e.lvalue) return {e, t, pass, Actual::Element};
            // A computed value needs backing storage for a one-element open array.
            Expr item = p.convert(std::move(e), t->base);
            e = Expr(t, Code());
            e.demand = item.demand;
            e.origin = at;
            e.rest.edit().items.push_back(std::move(item));
            return {e, t, pass, Actual::Elements};
        }
        if (!e.type->array() || e.type->packed || !compatible_elements(e.type->base, t->base, !p.pos->mode.delphi))
            error(*at, "expected an open array of '" + display_type(t->base) + "'", param->at, "parameter declared here");
        if (e.slice) return {e, t, pass, Actual::Slice};
        return {e, t, pass, e.type->kind == Kind::Dynamic ? Actual::Dynamic : Actual::Array};
    }
    if (ref) {
        if (same_storage(e.type, t, !p.pos->mode.delphi) || (e.type->cpp == t->cpp && renamed(e.type, t)) || (t->object_type && object_upcast(e.type, t)) ||
            (t == p.b.binary_file && e.type->kind == Kind::BinaryFile))
            return {e, t, pass, Actual::Variable};
        if (e.type->kind == Kind::Untyped || aliasable(p, e.type, t) || part_of(e.type, t) || renamed(e.type, t)) return {e, t, pass, Actual::Reinterpret};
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
    Expr callee(candidates.front()->type, cpp::name(candidates.front()));
    callee.origin = at;
    callee.sym = candidates.front();
    callee.candidates = &candidates;
    return resolve(p, callee, args, at, probe);
}

} // namespace calls

Optional<Expr> Parser::operator_call(At at, StringView operation, Vec<Expr> args, Type* target) {
    auto* r = calls::find_operator(*this, at, operation, args, target, false);
    if (!r) return {};
    Expr callee(r->result, cpp::name(r));
    callee.origin = at;
    callee.sym = r->sym;
    callee.bound_routine = true;
    return call(std::move(callee), std::move(args));
}

bool Expr::acts() const {
    return cpp::acts(code) || cpp::acts(rest->receiver) ||
        std::ranges::any_of(rest->items, [](const Expr& item) { return item.acts(); });
}

Code Parser::operand(const Expr& e, Code value, u32 flags, const char* name) const {
    if (e.is_type || e.is_constant()) flags |= SlotFlag::Constant;
    return cpp::slot(value, flags, name, e.type);
}

String nested_frame(Routine* caller, Routine* target, At at) {
    if (caller == target->parent) return caller->cpp + "_env";
    // Sibling routines share a frame. Only outer calls need parent links.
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
        if (args.size() == 1 && args[0].prepared_call && builtin_facts(s->name)->unary)
            return prepared_unary(std::move(args[0]), [&](Expr v) { return intrinsic(s->name, {v}, call_at); });
        for (Expr& arg : args) arg = hold(std::move(arg));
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
    // Inline expansion depends on source order. Binding order varies by build mode.
    bool expands = delphi && r && !r->nested && r->body && r->saves_selector() && c.follows(r);
    if (expands) c.groups->prepare(r);
    bool selector = expands && r->saved_selector;
    unsigned reserved = r && r->owner && !r->is_static ? (r->constructor ? 2 : 1) : 0;
    bool bound = !r && (callee.type->of_object || callee.type->nested);
    if (bound) reserved = 1;
    Vec<Argument> info;
    Vec<calls::Actual> actual;
    actual.reserve(args.size());
    info.reserve(args.size());
    Vec<Code> actuals(args.size());
    // The function can return a pointer directly or through a var or out parameter.
    const bool points = (r ? r->result : callee.type->result)->points() ||
        std::ranges::any_of(params, [](const Param& x) { return (x.pass == Pass::Var || x.pass == Pass::Out) && x.type->points(); });
    if (points && !(r && r->constructor)) keep_receiver(callee, call_at);
    bool effects = callee.acts();
    usize prepared = 0;
    for (usize i = 0; i < args.size(); ++i) {
        Expr& e = args[i];
        Type* t = i < params.size() ? params[i].type : e.type;
        if (t->kind != Kind::Proc && t->kind != Kind::Untyped && !e.is_type &&
            (e.bare_routine() || e.type->kind == Kind::Proc) && !passes_address(e, b.ptr, t, call_at->mode)) e = call(std::move(e), {});
        if (delphi && e.prepared_call) {
            prepared = i + 1;
            auto& plan = prepared_calls[e.prepared_call - 1];
            e.code = plan.value;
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
                // Width conversions normally prevent early capture before an
                // inline conditional. Bounds and lengths may retain their original width.
                if (!demand.bound && !demand.string_length) demand.calllike = false;
                demand.score |= 0x40;
                if (t->bytes == 1) demand.score |= 4;
                if (t->bytes == 8 || e.type->bytes == 8) demand.score |= 0xc00;
            }
        }
        actual.push_back(calls::bind(*this, e, i < params.size() ? &params[i] : nullptr));
        if (points) calls::keep_argument(*this, e, call_at);
        effects |= actual.back().writable() && cpp::detaches(e.code);
        if (actual.back().open()) demand = e.slice ? e.rest->items[0].demand : e.demand;
        info.push_back({demand, reg, real});
        effects |= e.acts();
    }

    // Prepare inline results in declaration order. For nested calls, hoist
    // only the setup and schedule the call with the other arguments.
    auto early = [&](usize i) {
        return i < prepared && ((args[i].prepared_call && info[i].demand.selector) ||
            (i + 1 < prepared && info[i].demand.calllike));
    };
    auto append = [](Steps& to, const Steps& from) { to.insert(to.end(), from.begin(), from.end()); };
    Steps before;
    for (usize i = 0; i < prepared; ++i) {
        if (actual[i].managed_out()) continue;
        if (args[i].prepared_call) append(before, prepared_calls[args[i].prepared_call - 1].steps);
        if (!early(i) || (args[i].prepared_call && info[i].demand.selector)) continue;
        actuals[i] = actual[i].lower(*this, &before, SlotFlag::Always);
        info[i].demand.score = 0;
    }

    // Evaluate each argument in Pascal order. Preserve references to variables.
    Steps steps, clears;
    Vec<Steps> declared_order;
    Vec<Code> outputs(args.size());
    bool own = cpp::is(callee.rest->receiver, "ps_self");
    bool receiver = delphi && r && reserved && callee.rest->receiver && !own && !r->constructor;
    bool sequence = effects && (args.size() > 1 ||
        (!args.empty() && (!r || receiver || (delphi && actual[0].split_bound()))));
    // Normally, clear managed out arguments first. In Delphi order,
    // evaluate their addresses with the other arguments, then clear
    // them in declaration order before this call.
    for (usize i = 0; i < args.size(); ++i) {
        if (!actual[i].managed_out()) continue;
        bool untyped = params[i].type->kind == Kind::Untyped;
        Code temp = operand(args[i], untyped ? args[i].target() : actual[i].lower(*this),
                            SlotFlag::Always | (actual[i].open() ? 0 : SlotFlag::Reference), "ps_out");
        Code clear = cpp::run(cpp::method(temp, "ps_clear"));
        if (sequence && delphi) {
            outputs[i] = temp;
            clears.push_back(clear);
        } else append(steps, {temp, clear});
        actuals[i] = untyped ? cpp::cast("void*", cpp::address(args[i].type, temp)) : temp;
    }
    // Only a declared parameter supplies the destination conversion. Keep
    // casts for C varargs and for runtime helpers that deduce argument types.
    bool declared = r && (!r->external || !unit || !unit->builtin);
    auto conversion = [&](usize i) {
        u32 flags = declared && i < params.size() && actual[i].form == calls::Actual::Value ? SlotFlag::Assigned : 0;
        return flags | (calls::overwritten(actual, i) ? SlotFlag::Copied : 0);
    };
    if (sequence) {
        const bool scheduled = delphi && !pascal;
        if (selector && delphi) declared_order.resize(args.size() + 1);
        Vec<Code> lengths(args.size());
        auto schedule = calls::schedule(actual, info, callee, reserved, receiver, !r, scheduled, cdecl);
        auto add = [&](usize i, const Steps& more) {
            append(steps, more);
            if (!declared_order.empty()) append(declared_order[i], more);
        };
        if (scheduled) {
            for (usize i = 0; i < actual.size(); ++i) {
                if (actual[i].split_bound())
                    lengths[i] = actual[i].form == calls::Actual::Slice
                        ? operand(args[i].rest->items[1], actual[i].bound_value(), 0, "len")
                        : cpp::slot(actual[i].bound_value(), 0, "len");
                // Evaluate an array result once before scheduling its address and bound.
                if (actual[i].array_result() && !actuals[i] && !early(i)) {
                    Steps result;
                    actuals[i] = actual[i].lower(*this, &result, SlotFlag::Always);
                    add(i, result);
                }
            }
        }
        for (auto step : schedule) {
            usize i = step.index;
            if (step.part == calls::Step::Receiver) {
                Code& self = callee.rest.edit().receiver;
                bool ref = callee.receiver_value ? false : r->owner->record_receiver();
                add(args.size(), {self = operand(callee, self, ref ? SlotFlag::Reference : 0, "self")});
            } else if (step.part == calls::Step::Target) {
                // Read the field at call time. Capture indexed targets by value.
                bool field = callee.sym && callee.sym->role == Role::Field;
                add(args.size(), {callee.code = operand(callee, field ? SlotFlag::Reference : 0)});
            } else if (outputs[i]) {
                add(i, {outputs[i]});
                outputs[i] = nullptr; // the hidden array bound shares this view
            } else if (actual[i].managed_out() || early(i) || args[i].is_constant() || args[i].is_type) {
                continue;
            } else if (step.part == calls::Step::Bound) {
                if (lengths[i]) add(i, {lengths[i]});
            } else if (!actuals[i]) {
                Steps operands;
                actuals[i] = actual[i].lower(*this, &operands, conversion(i), lengths[i]);
                add(i, operands);
            }
        }
    }
    for (usize i = 0; i < actual.size(); ++i) {
        if (actuals[i]) continue;
        u32 flags = conversion(i);
        actuals[i] = actual[i].lower(*this);
        if (flags & SlotFlag::Assigned) actuals[i] = cpp::assigned(actuals[i]);
        if (flags & SlotFlag::Copied) actuals[i] = cpp::make(actual[i].formal, {actuals[i]});
    }
    if (sequence) {
        append(steps, clears);
        // Arguments can reassign the procedure variable before the call.
        // C++ normally reads it first.
        Code* late = nullptr;
        if (!r) late = &callee.code;
        else if (!receiver && callee.rest->receiver && !own && !callee.type_receiver) late = &callee.rest.edit().receiver;
        if (late) steps.push_back(*late = operand(callee, *late, SlotFlag::Inline));
    }
    Type* ret = r ? r->result : callee.type->result;
    c.reference(r);
    Code code = nullptr;
    if (r && r->owner) {
        if (r->constructor && callee.owner && callee.owner->kind == Kind::ClassRef && !callee.inherited)
            ret = callee.owner->base;
        else if (r->constructor && !callee.inherited && !r->owner->object_type && r->owner->record_receiver() &&
                 !cpp::own_record(callee.rest->receiver)) ret = callee.owner;
        code = emit_call(r, callee, actuals);
    } else {
        Code function = r ? cpp::name(r) : callee.code;
        if (!r && callee.type->recursive_proc)
            function = cpp::cast(cpp::Fragment(proc_signature(callee.type)), function);
        if (!r && callee.type->plain_code()) function = nonnull(function);
        StringView name = r ? StringView(r->cpp) : StringView();
        if (r && r->nested && !r->external) function = cpp::text(nested_frame(proc, r, call_at) + "." + r->cpp, Level::Primary);
        // setjmp must save the Pascal caller's frame. A wrapper would have
        // returned before the matching longjmp.
        if (unit == c.system.module && (name == "ps_setjmp" || name == "ps_longjmp")) {
            actuals[0] = cpp::compute("ps_jump_context", {actuals[0]});
            code = cpp::call(name.substr(3), actuals);
        }
        if (r && r->precision_math && c.pc24_math.value_or(call_at->mode.pc24))
            code = cpp::compute("ps_pc_" + String(name.substr(Routine::math_prefix.size())), actuals);
        if (!code) code = cpp::call(function, actuals);
    }
    if (r && r->io_check && call_at->mode.io_check) code = cpp::splice(Level::Primary, {"(", code, ",ps_io_check())"});
    u32 plan = 0;
    if (delphi && selector) {
        Steps preparation = before;
        for (auto& s : declared_order) append(preparation, s);
        append(preparation, declared_order.empty() ? steps : clears);
        Code temp = cpp::slot(code, SlotFlag::Always);
        preparation.push_back(temp);
        Demand stored;
        stored.selector = true;
        prepared_calls.push_back({std::move(preparation), temp, stored});
        plan = prepared_calls.size();
    }
    // A value parameter's finalizer can change the assignment target.
    // Finish the call and its cleanup before assigning the result.
    if (ret != b.nothing && !ret->observable() &&
        std::ranges::any_of(params, [](const Param& p) { return p.pass == Pass::Value && p.type->observable(); })) {
        Code result = cpp::slot(code, SlotFlag::Always);
        code = cpp::order({result}, result);
    }
    code = cpp::order(steps, code);
    if (!before.empty()) {
        if (!selector && ret != b.nothing) {
            prepared_calls.push_back({before, code, {}});
            plan = prepared_calls.size();
        }
        code = cpp::order(before, code);
    }
    Expr e(ret, code);
    e.prepared_call = plan;
    e.terminates = r && r->no_return;
    e.invoked = true;
    e.releases = ret->observable();
    // Include hidden open array bounds in the register demand of nested calls.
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
