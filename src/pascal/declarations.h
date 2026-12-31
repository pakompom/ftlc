// MIT License, see LICENSE
#pragma once

#include "pascal/model.h"

namespace Ftl::Pascal::decl {

// declarations.cpp
Vec<At> names(Parser& p);
Vec<String> attributes(Parser& p);
Type* lookup_type(Parser& p);
Type* stored(Type* t, At at);
Type* signature_type(Parser& p, bool result, Pass pass = Pass::Value);
Generic* new_generic(Parser& p, At id, Vec<Generic::Parameter> parameters, bool routine = false);
void type_section(Parser& p, bool member = false);
void complete_types(Scope* scope);
bool hint(Parser& p, Symbol* binding = nullptr);
void static_storage(Parser& p, Symbol* sym);
void constants(Parser& p, bool member, bool resource = false);
void variables(Parser& p, bool threadvar, bool member);

// routines.cpp
bool routine_keyword(StringView word);
Convention convention(StringView word);
void external(Parser& p, At id, String& name, String& library);

// members.cpp
bool visibility(Parser& p);
Type* aggregate(Parser& p, At named, Kind k, bool packed);

// interfaces.cpp
String interface_guid(Parser& p, bool raw);
bool method_resolution(Parser& p, Type* t);
void implements(Parser& p, Type* t, Symbol* prop);

} // namespace Ftl::Pascal::decl

namespace Ftl::Pascal::rtti {

inline int visibility(Visibility v) {
    switch (v) {
        case Visibility::Private: case Visibility::StrictPrivate: return 0;
        case Visibility::Protected: case Visibility::StrictProtected: return 1;
        case Visibility::Public: return 2;
        case Visibility::Published: return 3;
    }
    return 0;
}
inline bool selected(const Type* t, const Symbol* s) {
    return t->rtti & (1 << (visibility(s->visibility) + (s->role == Role::Property ? 4 : 0)));
}


int kind(const Type* t);
bool publishable(const Type* t);
bool contiguous(const Type* enumeration);
String unit_title(const Type* t);

} // namespace Ftl::Pascal::rtti

namespace Ftl::Pascal::objects {

bool same_signature(Routine* r, Routine* parent, bool covariant = false);
String interface_tables(Compiler& c, Type* t, const String& linkage);
String counting_table(Type* t, Type* root);

} // namespace Ftl::Pascal::objects
