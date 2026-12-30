// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

// A generic keeps the tokens of its declaration and of any separate method
// bodies. Each specialization parses them again in a scope that binds the
// parameters to its arguments. Constants, layouts and overloads that depend
// on a parameter therefore follow the rules of ordinary declarations. Names
// outside that scope still resolve as of the original declaration.
namespace generic {

// Restores the binding order and unit around a replayed declaration. All of
// its names share the generic's own position in that order.
struct Replay {
    Compiler& c;
    u32 order;
    bool frozen;
    Module* module;
    Names* names;
    Replay(Compiler& compiler, Module* m, u32 limit, Instance* instance)
        : c(compiler), order(c.declaration_order), frozen(c.frozen_order), module(c.active_module), names(c.names) {
        c.declaration_order = limit;
        c.frozen_order = true;
        c.names = &instance->names;
        c.active_module = m;
        ++c.specialization_depth;
    }
    ~Replay() {
        c.declaration_order = order;
        c.frozen_order = frozen;
        c.active_module = module;
        c.names = names;
        --c.specialization_depth;
    }
};

static bool same_argument(const Argument& a, const Argument& b) {
    if (a.constant != b.constant) return false;
    if (a.constant) return a.type->kind == b.type->kind && a.value.value == b.value.value && a.value.text == b.value.text &&
        (!a.value.real || !b.value.real ? !a.value.real == !b.value.real : x87_cmp(*a.value.real, *b.value.real) == 0);
    return a.type == b.type || (a.type->name.empty() && b.type->name.empty() && same_storage(a.type, b.type));
}

// Parameters are visible to the declaration and to every separate body.
static void bind_names(Instance& instance, Scope* scope) {
    for (const auto& [name, symbol] : instance.scope->names) scope->names[name] = symbol;
}

static void check_constraint(Compiler& c, Instance& instance, usize i, At at) {
    const auto& parameter = instance.declaration->parameters[i];
    Type* t = instance.arguments[i].type;
    auto fail = [&](const String& expected) {
        error(*at, "type '" + display_type(t) + "' does not satisfy the constraint of '" + parameter.at->spelling() +
              "', expected " + expected, parameter.at, "constrained here");
    };
    Parser p(c, instance.scope, parameter.constraint);
    p.binding_limit = instance.declaration->limit;
    do {
        if (p.take("class")) {
            if (t->kind != Kind::Class) fail("a class");
        } else if (p.take("interface")) {
            if (t->kind != Kind::Interface) fail("an interface");
        } else if (p.take("constructor")) {
            if (t->kind != Kind::Class) fail("a class with a constructor");
        } else if (p.take("record")) {
            // Delphi describes any value type without a nil state.
            bool value = t->kind == Kind::Record && !t->object_type;
            if (parameter.at->mode.delphi) value |= t->object_type || t->ordinal() || t->real();
            if (!value) fail("a record");
        } else {
            At name = p.pos;
            Type* base = p.parse_type();
            if (base->kind != Kind::Class && base->kind != Kind::Interface) error(*name, "a type constraint must be a class or interface");
            // A forward declaration only guarantees its root.
            bool root = !t->members && t->kind == base->kind && !base->base;
            bool lists = t->kind == Kind::Class && base->kind == Kind::Interface ? implements(t, base) : inherits(t, base);
            if (!root && !lists) fail("a descendant of '" + display_type(base) + "'");
        }
    } while (p.take(","));
    if (!p.done()) p.fail("unexpected text in generic constraint");
}

} // namespace generic

Generic::Generic() = default;
Generic::~Generic() = default;

// A Delphi type name can denote an ordinary type and several generics.
// Choose the visible chain first, then resolve arity after parsing the
// arguments. Commas in a nested specialization do not count here.
Symbol* Symbol::type_variant(bool arguments) {
    for (auto* s = this; s; s = s->overload)
        if ((s->type->kind == Kind::Generic) == arguments) return s;
    return this;
}

Generic* Generic::by_arity(usize count) {
    for (auto* s = binding; s; s = s->overload)
        if (s->type->kind == Kind::Generic && s->type->generic->parameters.size() == count)
            return s->type->generic;
    return this;
}

// A description that is the same in every translation of the program.
String Compiler::type_key(const Type* t) const {
    String key = std::to_string(int(t->kind)) + t->cpp;
    // A declaration makes a type of its own, whatever it looks like.
    if (t->at) return key + "@" + t->tag;
    if (t->kind == Kind::Array) key += "[" + std::to_string(t->low) + "]";
    if (t->base && (t->kind == Kind::Pointer || t->array() || t->kind == Kind::Set || t->kind == Kind::ClassRef))
        return key + "<" + type_key(t->base) + ">";
    if (t->kind == Kind::Enum) key += "@" + t->tag;
    return key;
}

generic::Instance* Compiler::instantiate(Generic* declaration, Vec<generic::Argument> arguments, At at) {
    if (arguments.size() != declaration->parameters.size())
        error(*at, "wrong number of generic type arguments", declaration->at, "generic declared here");
    for (const auto& instance : declaration->instances) {
        bool same = true;
        for (usize i = 0; i < arguments.size() && same; ++i)
            same = generic::same_argument(instance->arguments[i], arguments[i]);
        if (same) return instance.get();
    }
    // A method can request another method with a larger argument type.
    // The emit queue breaks the C++ call chain, so count both kinds of nesting.
    if (method_depth + specialization_depth >= 64) error(*at, "generic specialization nesting exceeds 64");
    declaration->instances.push_back(std::make_unique<generic::Instance>());
    auto* instance = declaration->instances.back().get();
    instance->declaration = declaration;
    instance->arguments = std::move(arguments);
    String key;
    for (const auto& argument : instance->arguments) key += type_key(argument.type) + "=" + argument.value.code + ";";
    char suffix[24];
    std::snprintf(suffix, sizeof suffix, "_%016llx_", (unsigned long long)Words::hash(key));
    instance->names.prefix = declaration->binding->type->tag + suffix;
    {
        generic::Replay replay(*this, declaration->module, declaration->limit, instance);
        instance->scope = scope(declaration->scope);
        for (usize i = 0; i < instance->arguments.size(); ++i) {
            const auto& parameter = declaration->parameters[i];
            const auto& argument = instance->arguments[i];
            auto* name = define(instance->scope, parameter.at, argument.constant ? Role::Const : Role::Type, argument.type);
            if (argument.constant) name->value = argument.value;
            else if (parameter.constraint) generic::check_constraint(*this, *instance, i, at);
        }
        Parser p(*this, instance->scope, declaration->body);
        p.binding_limit = declaration->limit;
        p.instance = instance;
        if (declaration->routine) p.parse_routine(declaration->header, declaration->scope->members() ? declaration->scope->owner : nullptr,
                                                  declaration->class_method);
        else {
            instance->self = define(instance->scope, declaration->at, Role::Type, b.pending_type);
            define_specialization(p);
        }
    }
    pending_generics.push_back(instance);
    if (prepared_types && !specialization_depth) prepare_types();
    return instance;
}

void Compiler::define_specialization(Parser& p) {
    auto* instance = p.instance;
    Type* result = p.parse_type(instance->declaration->at);
    instance->self->type = result;
    // An alias may simply return an argument or a previously declared
    // type. Only a new type belongs to this specialization's identity.
    if (result->at == instance->declaration->at && !result->instance) instance->identify(result);
}

// Instances of a forward class keep their identity when it is completed.
void Compiler::complete_forward(Generic* declaration) {
    for (usize i = 0; i < declaration->instances.size(); ++i) {
        auto* instance = declaration->instances[i].get();
        generic::Replay replay(*this, declaration->module, declaration->limit, instance);
        Parser p(*this, instance->scope, declaration->body);
        p.binding_limit = declaration->limit;
        p.instance = instance;
        define_specialization(p);
    }
}

// Specialize a generic that nothing uses with plausible arguments, to find
// names that do not exist. Whether it worked says nothing about the generic.
bool Compiler::try_generic(Generic* declaration) {
    trial = true;
    Quiet quiet;
    try {
        Vec<generic::Argument> arguments;
        for (const auto& parameter : declaration->parameters) {
            Parser p(*this, declaration->scope, parameter.constraint);
            p.binding_limit = declaration->limit;
            generic::Argument argument{b.i32};
            if (parameter.constant) {
                argument.type = p.parse_type();
                bool text = argument.type->str();
                argument.value = text ? this->text("a") : ordinal_value(argument.type, 1);
                if (!text && !argument.type->ordinal()) return false;
                argument.constant = true;
            } else if (parameter.constraint) {
                if (p.is("class") || p.is("constructor")) argument.type = b.object;
                else if (p.is("record") || p.is("interface")) return false;
                else argument.type = p.parse_type();
            }
            arguments.push_back(std::move(argument));
        }
        instantiate(declaration, std::move(arguments), declaration->at);
        return true;
    } catch (const Error&) {
        // Leave the incomplete types behind. Nothing refers to them.
        pending_generics.clear();
        prepared_types = types.size();
        return false;
    }
}

void generic::Instance::identify(Type* type) {
    type->generic = declaration;
    type->instance = this;
    if (self) self->type = type;
}

void Compiler::prepare_generics() {
    // A specialization can precede its method definitions. Complete it
    // once the defining unit is bound, including any newly requested types.
    for (usize i = 0; i < pending_generics.size(); ++i) {
        auto* instance = pending_generics[i];
        for (const auto& definition : instance->declaration->definitions) {
            generic::Replay replay(*this, instance->declaration->module, definition.limit, instance);
            Scope* names = scope(definition.scope);
            generic::bind_names(*instance, names);
            Parser p(*this, names, definition.tokens);
            p.binding_limit = definition.limit;
            if (instance->declaration->routine) p.instance = instance;
            p.parse_routine(false, nullptr, definition.class_method);
        }
        if (instance->self) {
            Module* user = active_module;
            active_module = instance->declaration->module;
            use_type(instance->self->type);
            active_module = user;
        }
    }
    pending_generics.clear();
}

// Parse "<A, B: constraint; const C: Integer>" after a declared name.
Vec<Generic::Parameter> Parser::generic_parameters() {
    Vec<Generic::Parameter> result;
    expect("<");
    for (;;) {
        bool constant = take("const");
        usize first = result.size();
        do {
            At name = ident();
            for (const auto& prior : result)
                if (prior.at->text() == name->text())
                    error(*name, "duplicate identifier '" + name->spelling() + "'", prior.at, "previous declaration here");
            result.push_back({name, {}, constant});
        } while (take(","));
        if (take(":")) {
            At start = pos;
            int depth = 0;
            while (!done() && (depth || !(is(">") || is(">=") || is(";")))) {
                if (is("<")) ++depth;
                if (is(">")) --depth;
                if (is("shr") && pos->kind == TK::Symbol) depth -= 2;
                ++pos;
                if (depth < 0) fail("unexpected end of generic constraint");
            }
            if (start == pos) fail("expected generic constraint");
            for (usize i = first; i < result.size(); ++i) result[i].constraint = {start, pos};
        } else if (constant) fail("expected type of constant parameter");
        if (!take(";")) break;
    }
    // ">=" is one token in "TBox<T>=record".
    if (!is(">=")) expect(">");
    return result;
}

// Count the arguments in "<...>" without binding them. Outside a type
// position "<" can also be a comparison, so strict mode requires a complete
// list of names and constants followed by something other than an operand.
usize Parser::generic_arity(bool strict) const {
    if (!is("<")) return 0;
    usize count = 1;
    int depth = 0;
    for (At at = pos; at->kind != TK::End && (!end || at < end); ++at) {
        if (at->kind != TK::Symbol && !(at->kind == TK::Id && at->text() == "shr")) {
            if (at->kind == TK::Id && !at->escaped && strict &&
                (at->text() == "then" || at->text() == "do" || at->text() == "and" || at->text() == "or")) return 0;
            continue;
        }
        const String& s = at->text();
        if (s == "<") ++depth;
        else if (s == ">" || s == "shr" || s == ">=") {
            depth -= s == "shr" ? 2 : 1;
            if (depth > 0) continue;
            At next = at + 1;
            bool operand = next->kind == TK::Integer || next->kind == TK::Real || next->kind == TK::Text ||
                (next->kind == TK::Id && !(next->text() == "then" || next->text() == "do" || next->text() == "of" ||
                 next->text() == "to" || next->text() == "downto" || next->text() == "and" || next->text() == "or" ||
                 next->text() == "end" || next->text() == "else" || next->text() == "until" || next->text() == "is" ||
                 next->text() == "as" || next->text() == "in" || next->text() == "div" || next->text() == "mod"));
            return strict && operand ? 0 : count;
        } else if (s == "," && depth == 1) ++count;
        else if (s == ";" || s == ":=" || (strict && (s == "(" || s == ")" || s == "=" || s == "<>" || s == "@"))) return 0;
    }
    return 0;
}

Vec<generic::Argument> Parser::generic_arguments(Generic* declaration) {
    if (!take("<")) fail("generic type requires type arguments");
    ++generic_depth;
    Vec<generic::Argument> arguments;
    if (!is(">")) do {
        usize i = arguments.size();
        const Generic::Parameter* parameter = nullptr;
        for (auto* s = declaration->binding; s; s = s->overload) {
            const auto* g = s->type->generic;
            if (g && i < g->parameters.size() && g->parameters[i].constant) parameter = &g->parameters[i];
        }
        if (!parameter) {
            arguments.push_back({parse_type()});
            continue;
        }
        Parser q(c, declaration->scope, parameter->constraint);
        q.binding_limit = declaration->limit;
        Type* type = q.parse_type();
        At at = pos;
        bool context = constant_context;
        constant_context = true;
        Expr value = expression(2, type); // stop before the closing ">"
        constant_context = context;
        if (!value.is_constant()) error(*at, "expected a constant generic argument");
        bool negative = value.value < 0 && !value.type->uns;
        if (type->ordinal() && value.constant && (negative ? type->uns || value.value < type->low :
                (type->low > 0 && value.value < type->low) || u64(value.value) > u64(type->high)))
            error(*at, "generic argument is outside the range of '" + display_type(type) + "'");
        value = convert(std::move(value), type);
        arguments.push_back({type, std::move(value), true});
    } while (!pending_angle && take(","));
    // The scanner treats >> as a shift. Inside nested argument lists it
    // closes two lists, unlike the spelled-out operator SHR.
    if (pending_angle) pending_angle = false;
    else if (generic_depth > 1 && pos->kind == TK::Symbol && take("shr")) pending_angle = true;
    else expect(">");
    --generic_depth;
    return arguments;
}

Type* Parser::specialization(Type* type, At at, bool explicit_specialize) {
    Generic* declaration = type->kind == Kind::Generic ? type->generic :
        type->instance && type->generic->at->text() == at->text() && is("<") ? type->generic : nullptr;
    if (!declaration) {
        if (explicit_specialize || is("<")) error(*at, "type is not generic");
        return type;
    }
    if (!explicit_specialize && !at->mode.delphi) error(*at, "generic type requires specialize");
    if (!is("<")) error(*at, "generic type requires type arguments");
    auto arguments = generic_arguments(declaration);
    declaration = declaration->by_arity(arguments.size());
    declaration->binding->warn_deprecated(at);
    auto* instance = c.instantiate(declaration, std::move(arguments), at);
    if (instance->self->type == b.pending_type) error(*at, "incomplete generic type '" + at->spelling() + "'");
    return c.use_type(instance->self->type);
}

// Generic routines share a hidden name, apart from ordinary overloads.
String generic_name(const String& name) { return "$generic " + name; }

// Every declaration with the right number of parameters takes part in the
// overload resolution of an explicit specialization.
Expr Parser::specialized_routine(Symbol* first, At at) {
    auto arguments = generic_arguments(first->type->generic);
    Vec<Symbol*> found;
    for (auto* s = first; s; s = s->overload)
        if (s->type->generic->parameters.size() == arguments.size())
            found.push_back(c.instantiate(s->type->generic, arguments, at)->routine->sym);
    if (found.empty()) error(*at, "wrong number of generic arguments", first->at, "generic declared here");
    return overload_set(std::move(found), at);
}

Expr Parser::overload_set(Vec<Symbol*> found, At at) {
    Expr e(found[0]->type, found[0]->cpp);
    e.sym = found[0];
    e.origin = at;
    if (found.size() > 1) {
        c.overload_sets.emplace_back(new Vec<Symbol*>(std::move(found)));
        e.candidates = c.overload_sets.back().get();
    }
    return e;
}

// The type of a variable or parameter that takes its type from a value. An
// untyped constant gets the default type for its value.
Type* Compiler::value_type(const Expr& e) const {
    Type* t = e.type;
    if (e.is_type || !t || t == b.nothing || t == b.nil || t == b.set) return nullptr;
    if (t->kind == Kind::Int && e.constant && !e.explicit_ordinal && !t->at && t->bytes <= 4)
        return e.value > INT32_MAX ? b.i64 : b.i32;
    if (e.real && e.literal) return b.dbl;
    return t;
}

namespace generic {

// Deduce parameters by matching the declared type of each formal, still in
// token form, against the type of its actual argument.
struct Deduction {
    Compiler& c;
    Generic* g;
    Vec<Argument> found;

    static At next_argument(At at, At end) {
        for (int depth = 0; at < end; ++at) {
            if (at->kind == TK::Text || at->kind == TK::Id) continue;
            const String& s = at->text();
            if (!depth && (s == "," || s == ">")) break;
            if (s == "<") ++depth;
            if (s == ">") --depth;
            if (s == "shr") {
                if (depth <= 1) break;
                depth -= 2;
            }
        }
        return at;
    }

    bool match(At at, At end, Type* t, const Expr* e = nullptr) {
        if (at < end && at->text() == "specialize") ++at;
        if (at >= end || !t) return true;
        if (at + 1 == end) {
            for (usize i = 0; i < g->parameters.size(); ++i) {
                if (g->parameters[i].at->text() != at->text()) continue;
                auto& slot = found[i];
                if (slot.type && slot.type != t && !same_storage(slot.type, t)) {
                    // Mixed integer literals agree on the wider type.
                    if (slot.type->kind != Kind::Int || t->kind != Kind::Int || !e || !e->literal) return false;
                    return true;
                }
                slot.type = t;
                return true;
            }
            return true;
        }
        if (at->text() == "^" && t->kind == Kind::Pointer) return match(at + 1, end, t->base);
        if (at->text() == "array" && at[1].text() == "of") {
            if (e && t == c.b.set) {
                for (const auto& item : e->items)
                    if (!match(at + 2, end, c.value_type(item), &item)) return false;
                return true;
            }
            return t->array() && match(at + 2, end, t->base);
        }
        if (at[1].text() == "<") {
            for (Type* base = t; base; base = base->kind == Kind::Class ? base->base : nullptr) {
                if (!base->instance || base->generic->at->text() != at->text()) continue;
                At item = at + 2;
                for (const auto& argument : base->instance->arguments) {
                    At stop = next_argument(item, end);
                    if (!argument.constant && !match(item, stop, argument.type)) return false;
                    item = stop + 1;
                }
                return true;
            }
            return false;
        }
        return true;
    }

    bool run(const Vec<Expr>& args) {
        found.resize(g->parameters.size());
        At at = g->body.begin, end = g->body.end;
        while (at < end && at->text() != "(" && at->text() != ";" && at->text() != ":") ++at;
        usize i = 0;
        if (at < end && at->text() == "(") while (i < args.size()) {
            ++at;
            if (at->text() == ")") return false;
            usize names = 0;
            while (at < end && at->text() != ":" && at->text() != ";" && at->text() != ")") {
                if (at->text() == ",") ++names;
                ++at;
            }
            At type = at + 1;
            bool typed = at < end && at->text() == ":";
            int depth = 0;
            while (at < end && (depth || (at->text() != ";" && at->text() != ")" && at->text() != "="))) {
                if (at->text() == "(") ++depth;
                if (at->text() == ")") --depth;
                ++at;
            }
            At stop = at;
            while (at < end && at->text() != ";" && at->text() != ")") ++at;
            for (usize k = 0; k <= names && i < args.size(); ++k, ++i)
                if (typed && !match(type, stop, args[i].type == c.b.set ? args[i].type : c.value_type(args[i]), &args[i])) return false;
        }
        for (const auto& argument : found) if (!argument.type) return false;
        return i == args.size();
    }
};

} // namespace generic

Optional<Expr> Parser::deduced_routine(Symbol* first, const Vec<Expr>& args, At at) {
    Vec<Symbol*> found;
    for (auto* s = first; s; s = s->overload) {
        generic::Deduction deduction{c, s->type->generic, {}};
        if (deduction.run(args)) found.push_back(c.instantiate(s->type->generic, std::move(deduction.found), at)->routine->sym);
    }
    if (found.empty()) return {};
    return overload_set(std::move(found), at);
}

} // namespace Ftl::Pascal
