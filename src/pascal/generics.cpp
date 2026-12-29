// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

// Instantiation substitutes bound Pascal type identities. Names outside the
// parameter scope were resolved while parsing the declaration and are retained.
namespace generic {

struct Instance {
    Compiler& c;
    Generic* declaration;
    Vec<Type*> arguments;
    String suffix; // identifies the arguments in every generated name
    Type* result = nullptr;
    UnorderedMap<Type*, Type*> types;
    UnorderedMap<Scope*, Scope*> scopes;
    UnorderedMap<Symbol*, Symbol*> symbols;
    UnorderedMap<Routine*, Routine*> routines;
    Vec<Pair<Routine*, Routine*>> methods;

    bool owns(Routine* source) {
        if (!source) return false;
        return (source->owner && source->owner->generic_owner == declaration) || owns(source->parent);
    }

    Scope* scope(Scope* source) {
        if (!source) return nullptr;
        if (auto found = scopes.find(source); found != scopes.end()) return found->second;
        if (source != declaration->scope && (!source->owner || source->owner->generic_owner != declaration) &&
            !owns(source->routine))
            return source;
        auto* result = c.scope(scope(source->parent));
        scopes[source] = result;
        result->visibility = source->visibility;
        result->routine = routine(source->routine);
        if (source->owner) result->owner = type(source->owner);
        for (auto& [name, member] : source->names) result->names[name] = symbol(member, result);
        result->vars.clear();
        for (auto* variable : source->vars) result->vars.push_back(symbol(variable));
        return result;
    }

    Symbol* symbol(Symbol* source, Scope* dest = nullptr) {
        if (!source) return nullptr;
        if (auto found = symbols.find(source); found != symbols.end()) return found->second;
        if (!dest) {
            dest = scope(source->scope);
            if (dest == source->scope) return source;
            if (auto found = symbols.find(source); found != symbols.end()) return found->second;
        }
        if (source->overload) symbol(source->overload, dest);
        // Names derive from the declaration. A specialization requested by
        // one unit must not renumber the symbols of another.
        auto* unit = dest->module;
        unsigned numbered = unit ? unit->symbol_count : 0;
        auto* result = c.define(dest, source->at, source->role, type(source->type), source->name);
        if (unit) unit->symbol_count = numbered;
        if (source->role == Role::Field) result->cpp = source->cpp;
        else if (dest->owner && !dest->routine) result->cpp = dest->owner->tag + "_" + source->cpp;
        symbols[source] = result;
        result->declared_at = source->declared_at;
        result->deprecated = source->deprecated;
        if (source->scope->routine && source->role != Role::Routine) result->cpp = source->cpp;
        result->init = source->init;
        result->value = source->value;
        result->value.type = type(source->value.type);
        result->readonly = source->readonly;
        result->typed_const = source->typed_const;
        result->threadvar = source->threadvar;
        result->routine = routine(source->routine);
        if (result->routine) result->cpp = result->routine->cpp;
        if (source->role == Role::Result) result->cpp = dest->routine->cpp + "_result";
        result->visibility = source->visibility;
        result->variant = source->variant;
        result->default_property = source->default_property;
        result->indices = source->indices;
        for (auto& param : result->indices) param.type = type(param.type);
        if (source->fixed_index) result->fixed_index = std::make_unique<Expr>(*source->fixed_index);
        auto accessor = [&](const Symbol::Accessor& from, Symbol::Accessor& to) {
            to.owner = type(from.owner);
            for (auto* field : from.path) to.path.push_back(symbol(field));
        };
        accessor(source->reader, result->reader);
        accessor(source->writer, result->writer);
        result->composed = symbol(source->composed);
        result->ancestor = symbol(source->ancestor);
        result->extends_overloads = source->extends_overloads;
        return result;
    }

    Routine* routine(Routine* source) {
        if (!owns(source)) return source;
        if (auto found = routines.find(source); found != routines.end()) return found->second;
        auto* result = c.routine(source->at);
        *result = *source;
        result->specialization_depth = c.method_depth + c.specialization_depth;
        routines[source] = result;
        methods.push_back({source, result});
        result->owner = type(source->owner);
        result->parent = routine(source->parent);
        result->cpp = (result->owner ? result->owner->tag : result->parent->cpp) + "_" + source->cpp;
        if (source->external) result->cpp = source->cpp;
        result->result = type(source->result);
        for (auto& param : result->params) param.type = type(param.type);
        result->body = {};
        result->scope = nullptr;
        result->sym = symbol(source->sym);
        result->sym->routine = result;
        result->sym->cpp = result->cpp;
        result->children.clear();
        for (auto* child : source->children) result->children.push_back(routine(child));
        if (!c.generic_owner && !result->nested) c.functions.push_back(result);
        return result;
    }

    void complete() {
        for (usize i = 0; i < methods.size(); ++i) {
            auto [source, method] = methods[i];
            if (method->body || !source->body) continue;
            method->body = source->body;
            method->at = source->at;
            method->binding_limit = source->binding_limit;
            method->inline_hint = source->inline_hint;
            method->no_inline = source->no_inline;
            method->children.clear();
            for (auto* child : source->children) method->children.push_back(routine(child));
            method->scope = scope(source->scope);
        }
    }

    Type* type(Type* source) {
        if (!source) return nullptr;
        if (auto found = types.find(source); found != types.end()) return found->second;
        if (source->generic && source->kind != Kind::Generic) {
            Vec<Type*> arguments;
            for (auto* argument : source->arguments) arguments.push_back(type(argument));
            Type* result = c.specialize(source->generic, arguments, source->at);
            types[source] = result;
            if (source->members && result->members) {
                scopes[source->members] = result->members;
                for (auto& [name, member] : source->members->names) {
                    auto* bound = result->members->local(name);
                    for (auto* original = member; original && bound; original = original->overload, bound = bound->overload) {
                        symbols[original] = bound;
                        if (original->routine) routines[original->routine] = bound->routine;
                        if (original->role == Role::Type) types[original->type] = bound->type;
                    }
                }
            }
            return result;
        }
        if (source->generic_owner != declaration) return source;
        // Its own name is replaced below and must not use up another.
        auto* unit = std::exchange(c.active_module, nullptr);
        auto* result = c.type(source->kind, source->at);
        c.active_module = unit;
        *result = *source;
        result->module = c.active_module;
        result->tag = source->tag + suffix;
        result->generic_owner = c.generic_owner;
        if (source->kind == Kind::Record || source->kind == Kind::Proc) result->cpp = result->tag;
        if (source->kind == Kind::Class) result->cpp = result->tag + "*";
        types[source] = result;
        result->base = type(source->base);
        result->index = type(source->index);
        result->meta = type(source->meta);
        result->result = type(source->result);
        for (auto& param : result->params) param.type = type(param.type);
        for (auto*& iface : result->interfaces) iface = type(iface);
        result->members = scope(source->members);
        result->methods.clear();
        result->slots.clear();
        for (auto* method : source->methods) {
            auto* bound = routine(method);
            bool conversion = bound->operation == ":=" || bound->operation == "explicit";
            for (auto* prior : result->methods)
                if (prior->name == bound->name && same_parameter_types(prior->params, bound->params) &&
                    (!conversion || same_storage(prior->result, bound->result)))
                    error(*bound->at, "generic specialization produces duplicate method signatures",
                          prior->at, "other declaration here");
            result->methods.push_back(bound);
        }
        result->fields.clear();
        for (auto* field : source->fields) result->fields.push_back(symbol(field));
        result->default_prop = symbol(source->default_prop);
        result->refresh_cpp();
        return result;
    }
};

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

void Compiler::prepare_generics() {
    // A specialization can precede its method definitions. Complete it
    // once the defining unit is bound, including any newly requested types.
    Module* saved = active_module;
    ++specialization_depth;
    for (usize i = 0; i < pending_generics.size(); ++i) {
        auto* instance = pending_generics[i];
        active_module = instance->declaration->scope->module;
        use_type(instance->result);
        instance->complete();
    }
    --specialization_depth;
    active_module = saved;
    pending_generics.clear();
}

// A description that is the same in every translation of the program.
String Compiler::type_key(const Type* t) const {
    String key = std::to_string(int(t->kind)) + t->cpp;
    if (t->base && (t->kind == Kind::Pointer || t->array() || t->kind == Kind::Set || t->kind == Kind::ClassRef))
        return key + "<" + type_key(t->base) + ">";
    if (t->kind == Kind::Enum || t->at) key += "@" + t->tag;
    return key;
}

Type* Compiler::specialize(Generic* declaration, const Vec<Type*>& arguments, At at) {
    if (arguments.size() != declaration->parameters.size())
        error(*at, "wrong number of generic type arguments", declaration->at, "generic declared here");
    if (!declaration->body) error(*at, "incomplete generic declaration");
    if (arguments == declaration->parameters) return declaration->body;
    for (const auto& instance : declaration->instances)
        if (instance->arguments == arguments) return instance->result;
    // A method can request another method with a larger argument type.
    // The emit queue breaks the C++ call chain, so count both kinds of nesting.
    if (method_depth + specialization_depth >= 64) error(*at, "generic specialization nesting exceeds 64");
    ++specialization_depth;
    Generic* enclosing = generic_owner;
    generic_owner = nullptr;
    for (auto* argument : arguments)
        if (argument->generic_owner) generic_owner = argument->generic_owner;
    String key;
    for (auto* argument : arguments) key += type_key(argument) + ";";
    char suffix[24];
    std::snprintf(suffix, sizeof suffix, "_%016llx", (unsigned long long)Lexeme(std::move(key), {}).hash);
    auto instance = Unique<generic::Instance>(new generic::Instance{*this, declaration, arguments, suffix});
    for (usize i = 0; i < arguments.size(); ++i) instance->types[declaration->parameters[i]] = arguments[i];
    Type* result = instance->result = instance->type(declaration->body);
    generic_owner = enclosing;
    --specialization_depth;
    // An alias may simply return an argument or a previously declared type.
    // Only a new type belongs to this specialization's identity.
    if (declaration->body->generic_owner == declaration && !declaration->body->generic &&
        declaration->body->kind != Kind::Parameter) {
        result->generic = declaration;
        result->arguments = arguments;
    }
    if (!result->generic_owner && !instance->methods.empty()) pending_generics.push_back(instance.get());
    declaration->instances.push_back(std::move(instance));
    if (prepared_types && !specialization_depth && !generic_owner) prepare_types();
    return result;
}

Type* Parser::specialization(Type* type, At at, bool explicit_specialize) {
    Generic* declaration = type->kind == Kind::Generic ? type->generic :
        type->generic_owner && type->generic_owner->body == type && is("<") ? type->generic_owner :
        type->generic && type->generic->at->text() == at->text() && is("<") ? type->generic : nullptr;
    if (!declaration) {
        if (explicit_specialize || is("<")) error(*at, "type is not generic");
        return type;
    }
    if (!explicit_specialize && !at->mode.delphi)
        error(*at, "generic type requires specialize");
    if (!take("<")) error(*at, "generic type requires type arguments");
    ++generic_depth;
    Vec<Type*> arguments;
    if (!is(">")) do arguments.push_back(parse_type()); while (!pending_angle && take(","));
    // The scanner treats >> as a shift. Inside nested argument lists it
    // closes two lists, unlike the spelled-out operator SHR.
    if (pending_angle) pending_angle = false;
    else if (generic_depth > 1 && pos->kind == TK::Symbol && take("shr")) pending_angle = true;
    else expect(">");
    --generic_depth;
    declaration = declaration->by_arity(arguments.size());
    declaration->binding->warn_deprecated(at);
    Type* result = c.specialize(declaration, arguments, at);
    if (constant_context && c.generic_owner && result->generic_owner)
        error(*at, "dependent declaration expressions in generic types are unsupported");
    return c.use_type(result);
}

} // namespace Ftl::Pascal
