// MIT License, see LICENSE
#include "pascal/variants.h"

namespace Ftl::Pascal {

// Use only this module's tokens to detect an implicit Variants dependency
// so separate builds agree.
void Compiler::load_variants(Module* m) {
    static constexpr StringView names[] = {"variant", "olevariant", "pvariant", "polevariant", "vvariant"};
    Vec<const Lexeme*> words;
    for (StringView name : names)
        if (scanner.words.has_identifier(name)) words.push_back(scanner.words.identifier(name));
    if (words.empty() || m->path == "<system>" || m->path == "<variants>") return;
    auto mentions = [&](const Token& t) { return t.kind == TK::Id && contains(words, t.word->folded); };
    if (std::ranges::none_of(m->tokens, mentions)) return;
    auto it = units.find("variants");
    m->dependencies.push_back(it != units.end() ? it->second : load("<variants>", library_unit("variants")));
}
bool Compiler::uses_variants() const { return units.contains("variants"); }

namespace variant {

static At where(Parser& p, const Expr& e) { return e.origin ? e.origin : p.pos; }

static Expr call(Parser& p, At at, StringView name, Vec<Expr> args) {
    auto unit = p.c.units.find("variants");
    if (unit == p.c.units.end()) error(*at, "operations with a Variant need the unit Variants");
    Symbol* s = unit->second->exports->local(String(name));
    Expr callee(s->type, cpp::name(s));
    callee.sym = s;
    callee.origin = at;
    callee.bound_routine = true;
    return p.call(std::move(callee), std::move(args));
}

static Expr number(Parser& p, i64 n) { return ordinal_value(p.b.i32, n); }

static bool date(const Type* t) {
    for (; t; t = t->alias_of)
        if (t->name == "tdatetime" && t->module && t->module->path == "<system>") return true;
    return false;
}

// Box untyped integer constants in the smallest signed type that fits,
// falling back to QWord.
static int integer_type(const Expr& e) {
    const Type* t = e.type;
    if (t->kind == Kind::Enum) return holds::Int64;
    if (e.constant && !e.explicit_ordinal) {
        if (t->uns && e.value < 0) return holds::QWord;
        return e.value == i8(e.value) ? holds::ShortInt : e.value == i16(e.value) ? holds::SmallInt : e.value == i32(e.value) ? holds::Integer : holds::Int64;
    }
    bool uns = t->uns && (!t->base || u64(t->high) >> (8 * t->bytes - 1));
    switch (t->bytes) {
        case 1: return uns ? holds::Byte : holds::ShortInt;
        case 2: return uns ? holds::Word : holds::SmallInt;
        case 4: return uns ? holds::LongWord : holds::Integer;
        default: return uns ? holds::QWord : holds::Int64;
    }
}

// Empty marks unsupported array element types.
static int element_type(const Type* t) {
    switch (t->kind) {
        case Kind::Int: return integer_type(Expr(const_cast<Type*>(t), Code()));
        case Kind::Bool: return t->bytes <= 2 ? holds::Boolean : holds::Empty;
        case Kind::Float: return t->currency ? holds::Currency : t->bytes == 4 ? holds::Single : date(t) ? holds::Date : holds::Double;
        case Kind::String: return t->wide ? holds::OleStr : holds::String;
        case Kind::Variant: return holds::Variant;
        default: return holds::Empty;
    }
}

Optional<Expr> from_value(Parser& p, Expr e) {
    const Type* t = e.type;
    auto make = [&](const char* kind, const Vec<Code>& arguments) {
        Expr r(p.b.variant, cpp::compute("ps_variant_" + String(kind), arguments));
        r.demand = e.demand;
        r.static_value = e.is_constant();
        return r;
    };
    if (e.is_type) return {};
    if (t->kind == Kind::Int || t->kind == Kind::Enum) return make("integer", {cpp::number(cpp::literal_int, integer_type(e)), cpp::cast("int64_t", e.code)});
    if (t->kind == Kind::Bool) return make("boolean", {p.convert(e, p.b.boolean).code});
    if (t->real()) {
        if (t->currency) return make("currency", {e.code});
        return make("real", {cpp::number(cpp::literal_int, date(t) ? holds::Date : holds::Double), e.code});
    }
    if (t->text()) {
        // Variants preserve explicitly encoded text as UTF-16. AnsiString
        // and RawByteString keep the byte-string variant kind.
        bool encoded = t->byte_string() && t->code_page && t->code_page != cp_none;
        bool wide = t->wide || encoded || (t->base && t->base->wide);
        return make(wide ? "wide" : "text", {p.convert(e, wide ? p.b.wide : p.b.str).code});
    }
    if (t == p.b.nil) return make("wide", {cpp::compute("PsWide")});
    if (t->kind == Kind::Interface && !t->raw_interface) {
        // The variant takes its own reference, which can run a user-defined _AddRef.
        Expr r(p.b.variant, cpp::call("ps_variant_interface", {p.convert(e, p.b.iinterface).code}));
        r.demand = e.demand;
        return r;
    }
    if (t->kind == Kind::Dynamic && element_type(t->base)) {
        Code array = cpp::name("ps_items");
        Expr items(p.b.ptr, cpp::cast("void*", cpp::query(array, "raw"))), count(p.b.i64, cpp::query(array, "size"));
        Expr r = call(p, where(p, e), "sysvarofitems", {items, count, number(p, element_type(t->base)), number(p, type_bytes(t->base))});
        r.code = cpp::splice(Level::Primary, {"[&](const " + t->cpp + "& ps_items){return ", r.code, ";}(", e.code, ")"});
        return r;
    }
    return {};
}

Optional<Expr> to_value(Parser& p, Expr e, Type* t) {
    At at = where(p, e);
    auto by = [&](StringView name) { return call(p, at, name, {std::move(e)}); };
    auto finish = [&](Expr r) {
        r = p.convert(std::move(r), t, t->ordinal());
        r.origin = at;
        r.lvalue = false;
        return r;
    };
    switch (t->kind) {
        case Kind::Int: return finish(by(t->uns && t->bytes == 8 ? "sysvartounsigned" : "sysvartointeger"));
        case Kind::Enum: return finish(by("sysvartointeger"));
        case Kind::Bool: return finish(by("sysvartoboolean"));
        case Kind::Char: return finish(by(t->wide ? "sysvarfirstwidechar" : "sysvarfirstchar"));
        case Kind::Float: return finish(by(t->currency ? "sysvartocurrency" : date(t) ? "sysvartodate" : "sysvartoreal"));
        case Kind::String: case Kind::ShortString: return finish(by(t->wide ? "sysvartowidetext" : "sysvartotext"));
        case Kind::Interface: {
            if (t->raw_interface) return {};
            Expr r = by("sysvartointerface");
            if (t == p.b.iinterface) return r;
            r = p.hold(std::move(r));
            Expr out(t, cpp::call("ps_other_interface<" + t->cpp + ">", {cpp::cast("PsObject*", r.code), t->interface_id()}));
            out.releases = true;
            return out;
        }
        case Kind::Dynamic: {
            int kind = element_type(t->base);
            if (!kind) return {};
            Expr value(p.b.variant, "ps_from", true), items(p.b.ptr, cpp::cast("void*", cpp::query(cpp::name("ps_items"), "raw")));
            Expr r = call(p, at, "sysvarcopyitems", {value, items, number(p, kind), number(p, type_bytes(t->base))});
            Expr count = call(p, at, "sysvaritemcount", {value});
            Expr out(t, cpp::splice(Level::Primary, {"[&](const PsVariant& ps_from){" + t->cpp + " ps_items;ps_items.resize(", count.code, ");", r.code,
                                                     ";return ps_items;}(", e.code, ")"}));
            return out;
        }
        default: return {};
    }
}

Expr binary(Parser& p, At at, Expr left, Expr right) {
    // Keep these indices in sync with TSysVarOp and TSysVarRelation.
    static constexpr StringView operations[] = {"+", "-", "*", "/", "div", "mod", "and", "or", "xor", "shl", "shr", "**"};
    static constexpr StringView relations[] = {"=", "<>", "<", ">", "<=", ">="};
    auto apply = [&](auto& names, StringView routine, StringView type) -> Optional<Expr> {
        auto* found = std::ranges::find(names, StringView(at->text()));
        if (found == std::end(names)) return {};
        Type* selector = p.c.units.at("variants")->exports->local(String(type))->type;
        return call(p, at, routine, {std::move(left), std::move(right), ordinal_value(selector, found - names)});
    };
    for (const Expr* e : {&left, &right})
        if (e->is_type) error(*at, "expected operand of '" + at->text() + "'");
    if (!p.c.uses_variants()) error(*at, "operations with a Variant need the unit Variants");
    if (auto e = apply(operations, "sysvarbinary", "tsysvarop")) return std::move(*e);
    if (auto e = apply(relations, "sysvarrelates", "tsysvarrelation")) return std::move(*e);
    error(*at, "incompatible operands for '" + at->text() + "'");
}

Expr unary(Parser& p, At at, Expr e) {
    if (at->text() == "+") error(*at, "expected numeric operand of '+'");
    return call(p, at, at->text() == "not" ? "sysvarnot" : "sysvarnegate", {std::move(e)});
}

Expr element(Parser& p, Expr array, Vec<Expr> indices, At at) {
    Expr open(p.b.set, Code());
    open.array_constructor = true;
    open.origin = at;
    for (Expr& index : indices) open.rest.edit().items.push_back(p.convert(std::move(index), p.b.i64));
    Expr source = array;
    Expr value = call(p, at, "sysvarelement", {std::move(array), open});
    if (!p.is(":=")) return value;
    if (!source.writable()) error(*at, "cannot modify an element of a read-only value");
    // Defer the setter call until the right-hand side is available.
    Expr store = call(p, at, "sysvarsetelement", {std::move(source), Expr(p.b.variant, "ps_value", true), std::move(open)});
    value.code = cpp::place(value.code, cpp::splice(Level::Primary, {"PsElementSetter{[&](const PsVariant& ps_value){", store.code, ";}}"}));
    value.lvalue = true;
    return value;
}

} // namespace variant
} // namespace Ftl::Pascal
