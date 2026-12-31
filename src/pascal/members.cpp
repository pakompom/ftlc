// MIT License, see LICENSE
#include "pascal/declarations.h"

namespace Ftl::Pascal {

namespace decl {

static void field_group(Parser& p, Type* t, int arm, StringView terminator) {
    if (p.pos->mode.record_composition && p.peek(1) != ":" && p.peek(1) != "," && p.take("contains")) {
        if (t->kind != Kind::Record) p.fail("composition requires a record");
        At site = p.pos;
        Symbol* child;
        if (p.peek(1) != ":" && p.take("alias")) {
            child = t->members->local(p.ident()->text());
            if (!child || child->role != Role::Field || child->composed)
                error(*site, "expected an existing field for record composition");
        } else {
            At id = nullptr;
            if (p.peek(1) == ":") {
                id = p.ident();
                p.expect(":");
            }
            Type* nested = p.parse_type();
            child = p.c.define(t->members, id, Role::Field, nested, id ? String() : p.fresh_name("$"));
            child->variant = arm;
            t->fields.push_back(child);
        }
        Type* nested = child->type;
        if (nested->kind != Kind::Record || nested == t) error(*site, "expected a nested record");
        // Only the containing field occupies storage. Resolve the field path
        // on each access to bind Self correctly.
        for (const auto& entry : nested->members->names) {
            Symbol* member = entry.second;
            if (member->role != Role::Field && member->role != Role::Routine && member->role != Role::Property) continue;
            if (member->name[0] == '$') continue;
            if (t->members->local(member->name)) error(*site, "duplicate composed member '" + member->name + "'");
            Symbol* alias = p.c.define(t->members, site, member->role, member->type, member->name);
            alias->composed = child;
            alias->routine = member->routine;
            alias->variant = child->variant;
            alias->cpp = child->cpp + "." + member->field_path();
        }
        if (!p.is(terminator)) p.expect(";");
        return;
    }
    Vec<At> ids = names(p);
    p.expect(":");
    At at = p.pos;
    Type* field = stored(p.parse_type(), at);
    while (hint(p)) {}
    if (p.is(";") && p.peek(1) == "static" && p.peek(2) == ";") {
        p.pos += 3;
        for (At id : ids) static_storage(p, p.c.define(t->members, id, Role::Var, field));
        return;
    }
    for (At id : ids) {
        if ((!id->mode.delphi && t->kind == Kind::Class) || t->object_type) {
            if (auto* prev = p.scope->visible_member(t->base, id->text()))
                error(*id, "duplicate identifier '" + id->spelling() + "'", prev->at, "inherited member declared here");
        }
        Symbol* sym = p.c.define(t->members, id, Role::Field, field);
        sym->variant = arm;
        t->fields.push_back(sym);
    }
    if (!p.is(terminator)) p.expect(";");
}

static void variant_fields(Parser& p, Type* t, int arm, StringView terminator) {
    At tag = nullptr;
    if (p.peek(1) == ":") {
        tag = p.ident();
        p.expect(":");
    }
    Type* selector = p.parse_type();
    if (!selector->ordinal()) p.fail("expected ordinal variant selector");
    if (tag) {
        t->fields.push_back(p.c.define(t->members, tag, Role::Field, selector));
        t->fields.back()->variant = arm;
    }
    p.expect("of");
    do {
        do {
            p.ordinal();
            if (p.take("..")) p.ordinal();
        } while (p.take(","));
        p.expect(":");
        p.expect("(");
        int inner = int(t->arms.size());
        usize first = t->fields.size();
        t->arms.push_back({arm, {}});
        while (p.settle(), !p.take(")")) {
            if (p.take(";")) continue;
            if (p.take("case")) variant_fields(p, t, inner, ")");
            else field_group(p, t, inner, ")");
        }
        // A single field can live directly in the union. Give a group its
        // own member so C++ also accepts fields with converting constructors.
        if (first < t->fields.size() && (first + 1 < t->fields.size() || t->fields[first]->variant != inner))
            t->arms[inner].member = "ps_arm" + std::to_string(inner);
    } while (p.take(";") && !p.is(terminator));
}

static bool property_method(Routine* method, Symbol* prop, bool write) {
    const auto& spec = *prop->property;
    if (method->constructor || method->destructor) return false;
    if (spec.class_member ? !method->class_method || method->is_virtual : method->is_static) return false;
    if (write ? method->result->kind != Kind::Void : !same_storage(method->result, prop->type)) return false;
    usize n = spec.indices.size() + (spec.fixed_index ? 1 : 0) + usize(write);
    auto& params = method->params;
    if (params.size() < n || (params.size() > n && !params[n].def)) return false;
    for (usize i = 0; i < n; ++i) {
        const Param* index = i < spec.indices.size() ? &spec.indices[i] : nullptr;
        auto pass = [](Pass v) { return v == Pass::Const ? Pass::Value : v; };
        if (pass(params[i].pass) != (index ? pass(index->pass) : Pass::Value)) return false;
        Type* type = index ? index->type : prop->type;
        if (i == spec.indices.size() && spec.fixed_index) type = spec.fixed_index->type;
        if (!same_storage(params[i].type, type)) return false;
    }
    return true;
}

static Vec<Symbol*> property_path(Parser& p, Type* owner, Symbol* prop, bool write) {
    const auto& spec = *prop->property;
    Vec<Symbol*> path;
    Type* receiver = owner;
    for (;;) {
        At id = p.ident();
        Symbol* sym = p.scope->visible_member(receiver, id->text());
        if (!sym) {
            if (auto* hidden = receiver->member(id->text())) p.scope->require_access(hidden, id, nullptr, receiver);
            error(*id, "unknown property accessor '" + id->spelling() + "'");
        }
        if (sym->composed) error(*id, "property accessor must name the containing field explicitly");
        if (path.empty() && sym->role == Role::Routine) {
            for (auto* s = sym; s; s = s->overload) {
                if (!p.scope->accessible(s, receiver) || !property_method(s->routine, prop, write)) continue;
                path.push_back(s);
                return path;
            }
            error(*id, "incompatible property accessor '" + id->spelling() + "'", sym->at, "method declared here");
        }
        bool shared = sym->role == Role::Var && path.empty();
        if (!shared && (sym->role != Role::Field || (spec.class_member && path.empty())))
            error(*id, spec.class_member ? "expected a class variable or class method for property access"
                                          : "expected a field or method for property access");
        path.push_back(sym);
        if (!p.take(".")) {
            if (!spec.indices.empty() || !same_storage(sym->type, prop->type))
                error(*id, "incompatible property field '" + id->spelling() + "'", sym->at, "field declared here");
            return path;
        }
        if (sym->type->kind != Kind::Record) error(*id, "expected a record field in property accessor");
        receiver = sym->type;
    }
}

static Symbol* property(Parser& p, Type* t, bool class_member) {
    At id = p.ident();
    Vec<Param> indices;
    if (p.take("[")) indices = p.parameters("]");
    for (const Param& index : indices)
        if (index.def) error(*index.at, "property index cannot have a default value");
    const Property* inherited = nullptr;
    Type* type;
    Unique<Stored> fixed;
    if (indices.empty() && !p.is(":") && t->kind == Kind::Class && t->base) {
        Symbol* parent = p.scope->visible_member(t->base, id->text());
        if (!parent) {
            if (auto* hidden = t->base->member(id->text())) p.scope->require_access(hidden, id, t, t->base);
        }
        if (!parent || !parent->property)
            error(*id, "no inherited property '" + id->spelling() + "'");
        type = parent->type;
        inherited = parent->property.get();
        indices = inherited->indices;
        if (inherited->fixed_index) fixed = std::make_unique<Stored>(*inherited->fixed_index);
    } else {
        p.expect(":");
        type = p.parse_type();
    }
    if (!inherited && p.take("index")) {
        At at = p.pos;
        Expr value = p.constant_value();
        // Integer selectors bind to Integer even for Byte or Word constants.
        // Folded literals can have a wider intermediate than their value.
        if (!value.constant || !value.type->ordinal() ||
            (value.type->bytes > 4 && (!value.literal || value.value < INT32_MIN || value.value > UINT32_MAX)))
            error(*at, "property index must be an ordinal constant of at most 32 bits");
        if (value.type->kind == Kind::Int) value = ordinal_value(p.b.i32, i32(value.value), false);
        value.origin = at;
        fixed = std::make_unique<Stored>(std::move(value));
    }
    Symbol* prop = p.c.define(t->members, id, Role::Property, type);
    auto& spec = *prop->property;
    spec.class_member = class_member;
    // Delphi excludes properties of enum types without RTTI from the published list.
    bool published = prop->visibility == Visibility::Published && t->kind == Kind::Class && !class_member;
    if ((published || rtti::selected(t, prop)) && indices.empty() &&
        !(id->mode.delphi && type->kind == Kind::Enum && !rtti::publishable(type))) t->reflected.push_back(prop);
    spec.indices = std::move(indices);
    spec.fixed_index = std::move(fixed);
    if (inherited) {
        spec.reader = inherited->reader;
        spec.writer = inherited->writer;
        spec.streaming = inherited->streaming;
    }
    if (p.take("read")) spec.reader = {t, property_path(p, t, prop, false)};
    if (p.take("write")) spec.writer = {t, property_path(p, t, prop, true)};
    if (spec.reader.empty() && spec.writer.empty()) p.fail("expected property accessor");
    // These directives control property streaming only.
    if (class_member && (p.is("stored") || p.is("default") || p.is("nodefault")))
        p.fail("a class property has no streaming metadata");
    auto& streaming = spec.streaming;
    if (p.take("stored")) {
        At at = p.pos;
        streaming.stored = {};
        streaming.always = !p.is("false");
        if (!p.take("true") && !p.take("false")) {
            streaming.stored.owner = t;
            Type* receiver = t;
            do {
                At name = p.ident();
                Symbol* sym = p.scope->visible_member(receiver, name->text());
                if (!sym) p.scope->unknown(name, receiver);
                streaming.stored.path.push_back(sym);
                Type* result = sym->routine ? sym->routine->result : sym->type;
                if (!p.is(".") && result->kind != Kind::Bool) error(*at, "stored requires a Boolean member");
                receiver = result;
            } while (p.take("."));
        }
    }
    if (p.take("default")) {
        At at = p.pos;
        if (!spec.indices.empty() || !(type->ordinal() || (type->kind == Kind::Set && type->bytes <= 4)))
            error(*at, "property cannot have a default value");
        Expr value = p.constant_value(type);
        if (value.constant && (value.value < INT32_MIN || value.value > i64(UINT32_MAX)))
            error(*at, "property default must fit in 32 bits");
        value = p.convert(std::move(value), type);
        u32 bits = 0;
        for (usize i = 0; type->kind == Kind::Set && i < 4 && i < value.text.size(); ++i) bits |= u32(u8(value.text[i])) << (8 * i);
        streaming.initial = type->kind == Kind::Set ? i32(bits) : i32(value.value);
    } else if (p.take("nodefault")) streaming.initial.reset();
    if (p.scope->visibility == Visibility::Published && !class_member && (!spec.indices.empty() || (!rtti::publishable(type) && !(id->mode.delphi && type->kind == Kind::Enum))))
        error(*id, "a property of type '" + display_type(type) + "' cannot be published");
    if (t->kind == Kind::Class && !class_member && p.take("implements")) implements(p, t, prop);
    p.expect(";");
    if (p.take("default")) {
        if (spec.indices.empty()) error(*id, "default property must be indexed");
        if (t->default_prop) error(*id, "duplicate default property", t->default_prop->at, "first default property");
        spec.default_property = true;
        t->default_prop = prop;
        p.expect(";");
    } else if (inherited && inherited->default_property && !t->default_prop) {
        spec.default_property = true;
        t->default_prop = prop;
    }
    while (hint(p, prop)) {
        while (hint(p, prop)) {}
        p.expect(";");
    }
    return prop;
}

bool visibility(Parser& p) {
    if (p.peek(1) == ":" || p.peek(1) == "," || p.peek(1) == "=") return false;
    return p.is("public") || p.is("private") || p.is("protected") || p.is("published") || p.is("strict");
}

Type* aggregate(Parser& p, At named, Kind k, bool packed) {
    At keyword = p.next();
    At id = named ? named : keyword;
    Type* type = nullptr;
    if (named) {
        Symbol* old = p.scope->local(named->text());
        if (old && old->role == Role::Type) old = old->type_variant(false);
        if (old && old->role == Role::Type && old->type->kind == k && !old->type->members
            && k != Kind::Record && !p.is(";")) {
            type = old->type;
            old->at = id;
            type->at = id;
            type->completed_at = ++p.c.declaration_order;
        }
    }
    if (!type) {
        type = p.c.type(k, id);
        // Array and pointer types can capture the representation before an interface is complete.
        if (k == Kind::Interface && keyword->mode.raw_interfaces) {
            type->raw_interface = true;
            type->cpp = "PsRawInterface";
        }
        if (named) {
            type->name = named->text();
            Symbol* binding = p.scope->local(type->name);
            if (binding->at != named)
                error(*named, "duplicate identifier '" + named->spelling() + "'", binding->at, "previous declaration here");
            binding->type = type;
            if (p.instance && p.instance->declaration->at == named) p.instance->identify(type);
        }
    }
    type->packed = packed;
    type->rtti = keyword->mode.rtti;
    type->alignment = packed ? 1 : keyword->mode.alignment;
    if ((k == Kind::Class || k == Kind::Interface) && p.is(";")) {
        type->completed_at = UINT32_MAX;
        return type;
    }
    type->members = p.c.scope(p.scope);
    type->members->owner = type;
    type->defining = true;
    if (k == Kind::Helper) {
        p.expect("helper");
        if (p.take("(")) {
            At name = p.pos;
            type->parent_helper = lookup_type(p);
            if (type->parent_helper->kind != Kind::Helper) error(*name, "expected a parent helper type");
            p.expect(")");
        }
        p.expect("for");
        type->base = lookup_type(p);
        if (type->base == p.b.extended) type->base = p.b.dbl;
        Kind target = type->base->kind;
        if (target == Kind::Helper || target == Kind::ClassRef || target == Kind::Forward || target == Kind::Proc)
            error(*id, "type '" + display_type(type->base) + "' cannot be extended by a helper");
        bool object = target == Kind::Class || target == Kind::Interface;
        if (keyword->text() == "record" ? object : keyword->text() == "class" && target != Kind::Class)
            error(*id, "invalid target for a " + keyword->text() + " helper");
        // A derived helper may target the same type or a descendant.
        if (type->parent_helper) {
            if (keyword->text() == "record" && keyword->mode.delphi) error(*id, "a record helper cannot have a parent helper");
            Type* extended = type->parent_helper->base;
            auto* target = type->base;
            while (target->alias_of && target != extended) target = target->alias_of;
            if (target != extended && !same_storage(type->base, extended) && !inherits(type->base, extended))
                error(*id, "helper must extend '" + display_type(extended) + "' or a descendant");
        }
        type->base->has_helpers = true;
        // A nested helper is active outside the enclosing class or record.
        Scope* scope = p.scope;
        while (scope->members()) scope = scope->parent;
        scope->helpers.push_back({type, p.c.binding_limit()});
    }
    if (k == Kind::Class && type != p.b.object) type->base = p.b.object;
    if (k == Kind::Interface && !type->raw_interface) {
        type->base = p.b.iinterface; // null when declaring IInterface itself
    }
    if (keyword->text() == "objcclass") {
        p.expect("external");
        type->base = nullptr;
        type->objc_name = id->spelling();
        if (p.take("name")) {
            if (p.pos->kind != TK::Text) p.fail("expected Objective-C class name");
            type->objc_name = p.next()->text();
            if (type->objc_name.empty()) error(*id, "empty Objective-C class name");
        }
        if (p.is(";")) {
            type->defining = false;
            return type;
        }
    }
    type->object_type = keyword->text() == "object";
    if (k == Kind::Class || k == Kind::Interface || type->object_type) {
        if (k != Kind::Interface && p.take("sealed")) type->sealed = true;
        else p.take("abstract");
        if (p.take("(")) {
            auto ancestor = [&]() {
                At name = p.pos;
                Type* t = lookup_type(p);
                if ((t->kind == Kind::Class || t->kind == Kind::Interface) && !t->members)
                    error(*name, "incomplete ancestor type '" + name->spelling() + "'", t->at, "forward declaration");
                return t;
            };
            Type* parent = ancestor();
            if ((parent->kind != k && !(k == Kind::Class && parent->kind == Kind::Interface)) ||
                parent->object_type != type->object_type) error(*id, "invalid ancestor type");
            if (parent->objc_name.empty() != type->objc_name.empty()) error(*id, "invalid Objective-C ancestor");
            if (parent->sealed) error(*id, "cannot inherit from sealed type '" + display_type(parent) + "'");
            for (Type* t = parent; t; t = t->base)
                if (t == type) error(*id, "circular inheritance");
            if (k == Kind::Class && parent->kind == Kind::Interface) type->interfaces.push_back(parent);
            else {
                type->base = parent;
                if (keyword->mode.inherit_rtti) type->rtti |= parent->rtti;
            }
            if (k == Kind::Interface) {
                type->raw_interface = parent->raw_interface;
                type->cpp = parent->cpp;
            }
            while (p.take(",")) type->interfaces.push_back(ancestor());
            p.expect(")");
            // "class(TBase);" defines a fieldless subclass. "class;" is a forward declaration.
            if (p.is(";")) return type;
        }
        if (k == Kind::Interface && p.take("[")) {
            type->guid = interface_guid(p, type->raw_interface);
            p.expect("]");
        }
    }
    Scope* enclosing = p.scope;
    p.scope = type->members;
    if (k == Kind::Class) {
        type->publishes = keyword->mode.published || (type->base && type->base->publishes);
        if (type->publishes) p.scope->visibility = Visibility::Published;
    }
    usize known_fields = type->fields.size(), known_methods = type->methods.size();
    auto publish = [&] {
        for (; known_fields < type->fields.size(); ++known_fields) {
            Symbol* field = type->fields[known_fields];
            if (field->visibility != Visibility::Published) {
                if (rtti::selected(type, field) && field->name[0] != '$') type->reflected.push_back(field);
                continue;
            }
            Type* t = field->type;
            if (t->kind != Kind::Class && t->kind != Kind::Interface)
                error(*field->at, "a field of type '" + display_type(t) + "' cannot be published, only an object or interface can");
            if (!field->at->mode.delphi && t->kind == Kind::Class && t->members && !t->defining && !t->publishes)
                error(*field->at, "the class of a published field must be compiled with {$M+}");
            type->reflected.push_back(field);
        }
        for (; known_methods < type->methods.size(); ++known_methods)
            if (Symbol* method = type->methods[known_methods]->sym; method->visibility == Visibility::Published)
                type->reflected.push_back(method);
    };
    // A visibility change can end a section even when all its declarations
    // were excluded by conditionals.
    auto empty_section = [&] {
        p.settle();
        return visibility(p);
    };
    while (publish(), p.settle(), !p.take("end")) {
        if (p.take(";") || method_resolution(p, type)) continue;
        bool strict = (p.peek(1) == "private" || p.peek(1) == "protected") && p.take("strict");
        if (k == Kind::Interface && !p.is("property") && !p.is("procedure") && !p.is("function"))
            p.fail("an interface only has methods and properties");
        if (visibility(p)) {
            if (p.is("private")) p.scope->visibility = strict ? Visibility::StrictPrivate : Visibility::Private;
            else if (p.is("protected")) p.scope->visibility = strict ? Visibility::StrictProtected : Visibility::Protected;
            else if (p.is("published") && k == Kind::Class) {
                p.scope->visibility = Visibility::Published;
                type->publishes = true;
            } else p.scope->visibility = Visibility::Public;
            ++p.pos;
            continue;
        }
        if (p.take("type")) {
            if (!empty_section()) type_section(p, true);
            continue;
        }
        if (p.take("const")) {
            if (!empty_section()) constants(p, true);
            continue;
        }
        if (p.take("case")) {
            if (k == Kind::Helper) p.fail("a helper cannot add fields");
            variant_fields(p, type, -1, "end");
            publish();
            p.expect("end");
            break;
        }
        Vec<String> attrs;
        if (p.is("[")) {
            attrs = attributes(p);
            if (p.is("class") || routine_keyword(p.peek()) || visibility(p))
                p.fail("attributes require a field or property");
        }
        bool class_member = p.take("class");
        if (p.take("property")) {
            auto* prop = property(p, type, class_member);
            if (!attrs.empty()) p.c.attributes.emplace(prop->at, std::move(attrs));
        } else if (routine_keyword(p.peek()) || (!p.pos->mode.delphi && p.is("generic") && p.peek(1) != ":" && p.peek(1) != ","))
            p.parse_routine(true, type, class_member);
        else if (class_member && (p.is("threadvar") || p.is("var"))) {
            bool threadvar = p.next()->text() == "threadvar";
            if (!empty_section()) variables(p, threadvar, true);
        } else if (class_member) p.fail("expected class member");
        else if (k == Kind::Helper) p.fail("a helper cannot add fields");
        else {
            if (p.take("var") && (empty_section() || p.is("case"))) continue;
            field_group(p, type, -1, "end");
            if (!attrs.empty()) {
                if (known_fields == type->fields.size()) p.fail("attributes require an instance field");
                for (usize i = known_fields; i < type->fields.size(); ++i)
                    p.c.attributes.emplace(type->fields[i]->at, attrs);
            }
        }
    }
    type->defining = false;
    if (type->object_type) {
        type->has_vmt = type->base && type->base->has_vmt;
        bool needs_table = std::ranges::any_of(type->methods, [](Routine* r) {
            return r->is_virtual || r->constructor || r->destructor;
        });
        if (needs_table && !type->has_vmt) {
            auto* table = p.c.define(type->members, nullptr, Role::Field, p.b.metaclass, "$vmt");
            table->cpp = "vmt";
            type->fields.push_back(table);
            type->has_vmt = true;
        }
    }
    complete_types(type->members);
    p.scope = enclosing;
    return type;
}

} // namespace decl

} // namespace Ftl::Pascal
