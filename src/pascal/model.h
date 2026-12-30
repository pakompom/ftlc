// MIT License, see LICENSE
#pragma once

#include "pascal/scanner.h"
#include "pascal/order.h"

namespace Ftl::Pascal {

struct Module;
struct Scope;
struct Type;
struct Symbol;
struct Routine;
struct Compiler;
struct Groups;
class Preload;

// Whether generated text contains a name, as a whole word.
bool mentions(StringView code, StringView name);

// The unit-level names that occur in generated text.
class Mentions {
    UnorderedSet<StringView> names;

public:
    void scan(StringView text);
    // Names outside the units' own namespace are not tracked.
    bool contains(StringView name) const { return !name.starts_with("u") || names.contains(name); }
    const UnorderedSet<StringView>& all() const { return names; }
};

struct Parser;
struct DefaultArgument;
struct Generic;
namespace generic { struct Instance; }
using At = const Token*;
struct Range {
    At begin = nullptr;
    At end = nullptr; // exclusive
    explicit operator bool() const { return begin != nullptr; }
};

// Generated names belong to a unit, a routine or a specialization, and are
// numbered there. The same declaration gets the same name in every object.
struct Names {
    String prefix;
    unsigned symbols = 0, routines = 0;
    StringMap<unsigned> types;
};

enum class Kind : u8 {
    Void, Untyped, Int, Bool, Char, Float, Enum, String, ShortString, Pointer,
    Record, Class, ClassRef, Interface, Array, Dynamic, Open, Set, Proc, Opaque, Nil, Forward, Helper,
    Generic, Variant
};
enum class Role : u8 { Type, Var, Const, Routine, Field, Property, Result, Unit, Intrinsic, Label };
enum class Visibility : u8 { Public, Published, Private, Protected, StrictPrivate, StrictProtected };
enum class Convention : u8 { Default, Register, Stdcall, Pascal, Cdecl, Cppdecl, Safecall, Syscall };

// Several source conventions share the native calling convention on 64-bit
// targets. Keep the spelling for Delphi argument evaluation order.
inline Convention procedure_abi(Convention cc) {
    return cc == Convention::Register || cc == Convention::Stdcall || cc == Convention::Pascal
        ? Convention::Default : cc;
}
enum class Pass : u8 { Value, Const, Var, Out, ConstRef };
enum class Designator : u8 { Value, TypeOf, TypeQuery };

struct Param {
    At at = nullptr;
    String name;
    Type* type = nullptr;
    Pass pass = Pass::Value;
    const DefaultArgument* def = nullptr;
};

struct PrintFormat;
struct Projection;
struct Concat;
struct Expr {
    Type* type = nullptr;
    At origin = nullptr;
    String code;
    // Unknown forms stay expensive. Binding propagates this estimate only
    // through scalar loads, casts and ordinary scalar operations.
    u8 accessor_cost = 255;
    bool accessor_projection = false;
    unsigned scalar_cost() const { return is_constant() ? 0 : accessor_cost; }
    bool lvalue = false;
    bool readonly = false;
    bool writable_view = false; // Slice can lend elements, not the descriptor itself
    bool invoked = false; // expression itself is a call, not just one of its operands
    bool interface_result = false; // a call or cast produced this COM interface
    bool static_value = false; // constant, but not necessarily folded (sets, pointers)
    bool numeric_address = false; // value is a known address, including nil
    Routine* closure = nullptr; // anonymous routine, not yet converted to a callable value
    Symbol* sym = nullptr;
    Symbol* storage = nullptr; // fixed offset within this declaration, also retained by @
    bool constant = false; // known integer/ordinal
    bool unsigned_bits = false; // signedness of the full constant before narrowing its inferred type
    bool explicit_ordinal = false; // force the full range of the cast type in Delphi integer arithmetic
    Symbol* generic = nullptr; // routine whose parameters follow from the call's arguments
    u32 prepared_call = 0; // 1-based index into the current parser's saved argument plans
    u32 use = 0; // direct storage operand in the current statement, one-based
    bool terminates = false; // a direct call with no normal continuation
    i64 value = 0;
    bool literal = false, nonnegative = false, typed_text = false;
    Optional<X87Bits> real;
    String text; // literal bytes, or a full bitmap for a constant set constructor
    bool is_type = false;
    bool effect = false;
    bool inherited = false;
    bool bound_routine = false;
    bool type_receiver = false;
    bool array_constructor = false; // plain [a,b] can still bind as an open array
    bool address = false, untyped_address = false;
    Demand demand;
    String write; // alternate writable lvalue, e.g. detached string element
    Shared<const Projection> borrow; // storage backing a projected view or address
    String receiver;
    Shared<const Expr> receiver_value; // record storage needed by a scheduled receiver
    Type* owner = nullptr;
    const Vec<Symbol*>* candidates = nullptr; // only when overloads span lexical scopes
    Vec<Expr> items; // constructor elements, property indices or the two Slice operands
    bool slice = false;
    Type* set_element = nullptr; // inferred ordinal type, untyped for mixed open-array constructors
    At duplicate_element = nullptr;
    Shared<const PrintFormat> format;
    Shared<const Concat> concat; // operands of a string sum, before joining them
    bool runtime_call = false; // calls the runtime, which cannot write Pascal variables
    Expr() = default;
    Expr(Type* t, String c, bool lv = false) : type(t), code(std::move(c)), lvalue(lv) {}
    String target() const { return write.empty() ? code : write; }
    bool writable() const { return lvalue && !is_type && !readonly; }
    bool writable_argument(Type* formal) const;
    bool is_constant() const;
    bool bare_routine() const { return address && !untyped_address; }
    Type* set_base(Type* raw_set) const;
};

// C++ references and pointer-sized values do not extend the lifetime of the
// managed storage from which they were selected. Retain the operands in the
// consumer's scope, then reconstruct the selection using their saved names.
struct Projection {
    enum class Access : u8 { Data, Raw, Expression };
    struct Offset {
        Type* pointer;
        String index;
        bool subtract, index_first;
    };
    Type* owner = nullptr;
    Access access = Access::Expression;
    // Root address projections keep typed offsets in source order. Casts
    // change the next offset's stride without changing this owner.
    String initializer;
    Vec<Offset> offsets;
    Vec<Expr> operands;
    Vec<String> names;
    // Bodies come from ordinary typed lowering. Names are lexical bindings,
    // never placeholders to find and replace inside generated C++.
    String code, write;
    Projection() = default;
    Projection(Type* t, Access a, String init) : owner(t), access(a), initializer(std::move(init)) {}
    Shared<const Projection> offset(Type* ptr, String index, bool subtract, bool index_first) const;
    String capture(Parser& p, String& prefix, const String& held) const;
    String project(Parser& p, Type* pointer) const;
};

// A chain of string additions allocates its result once. Operands are
// evaluated from left to right. Those a later operand could change are
// copied to named values in the prefix first.
struct Concat {
    struct Part {
        String code;
        bool stable; // a literal or a named copy
    };
    String prefix;
    Vec<Part> parts;
    String list() const;
};

// Both qualifiers can be calls. Keep their source and effects until the
// intrinsic schedules the complete argument, including any destination.
struct PrintFormat {
    Expr width, precision;
};

enum class Access : u8 { Read, Write, Update, Address, Unevaluated };
struct StorageUse {
    Symbol* symbol;
    At at;
    Access mode;
};

struct Assignment {
    enum Form : u8 { ValueFirst, AddressFirst, Setter } kind;
    Expr place, value;
    String prefix; // owners retained through an address-first store
};

struct DefaultArgument {
    // Forward declarations compare the original constant, even when two
    // different constants would round to the same parameter value.
    Expr source, value;
};

struct Symbol {
    At at = nullptr;
    At deprecated = nullptr; // directive or its optional message, local to this name
    void warn_deprecated(At use) const;
    Symbol* type_variant(bool arguments);
    u32 declared_at = 0; // binding order, independent of source files and emitted names
    Role role = Role::Var;
    String name, cpp;
    Type* type = nullptr;
    Scope* scope = nullptr;
    Routine* routine = nullptr;
    Symbol* overload = nullptr;
    Symbol* ancestor = nullptr; // tail of a method group links to the nearest inherited group
    Symbol* composed = nullptr; // nested field through which this member is visible
    Unique<Expr> value; // of a constant, or how to read untyped storage
    String init;
    bool boxed = false; // lives in its routine's shared box
    String box_reference() const;
    bool absolute = false;
    Symbol* absolute_target = nullptr;
    bool referenced = false;
    bool threadvar = false, typed_const = false, readonly = false;
    Visibility visibility = Visibility::Public;
    String external_name, library;
    // A descendant can replace just one of the two accessors. Each path
    // uses the access rights of the class that bound it.
    struct Accessor {
        Type* owner = nullptr;
        Vec<Symbol*> path;
        bool empty() const { return path.empty(); }
    };
    Accessor reader, writer;
    // What a published property tells the streaming system.
    struct Streaming {
        Accessor stored;
        bool always = true; // without an accessor
        Optional<i32> initial;
    };
    Shared<const Streaming> streaming;
    Vec<Param> indices;
    Unique<Expr> fixed_index; // index directive, independent of explicit [] parameters
    bool default_property = false, extends_overloads = false;
    int variant = -1; // index into the type's arms, -1 for regular fields
    bool class_member = false; // class property, usable without an instance
    // The routine whose frame holds this name. Static members of a type
    // declared inside a routine still have a single global instance.
    Routine* frame() const;
};

// Most names use the declaration chain directly. A use site can also
// combine several chains, e.g. a unit's public and private overloads.
struct Overloads {
    Symbol* head;
    const Vec<Symbol*>* merged;
    usize index = 0;
    explicit Overloads(const Expr& e) : head(e.sym), merged(e.candidates) {}
    bool multiple() const { return merged || head->overload || head->extends_overloads; }
    Symbol* next(bool method_pointer = false) {
        if (merged) return index < merged->size() ? (*merged)[index++] : nullptr;
        Symbol* item = head;
        if (item) {
            head = item->overload;
            if (!head && (method_pointer || item->extends_overloads)) head = item->ancestor;
        }
        return item;
    }
};

struct Type {
    Module* module = nullptr;
    Kind kind = Kind::Void;
    Generic* generic = nullptr; // declaration, or source of this specialization
    generic::Instance* instance = nullptr;
    At at = nullptr;
    At declared = nullptr; // the name that its declaration gives it, if any
    String name, cpp; // folded Pascal name and complete C++ type spelling
    Type* base = nullptr; // pointee, element, ordinal base, parent, or instance type
    Type* index = nullptr; // declared ordinal type of a fixed array's index
    Type* meta = nullptr; // class of this class
    i64 low = 0, high = 0;
    i64 bytes = 0;
    int first_bit = 0; // the element that a set's storage starts with
    bool uns = false, packed = false, wide = false, extended = false;
    bool currency = false; // Float with four fixed decimals, stored as an integer
    bool pointer_math = false; // retained from the ^T declaration, independent of the current switch
    int alignment = 8;
    Scope* members = nullptr;
    Vec<int> arms; // enclosing arm of each variant arm, -1 at the outer level
    Type* parent_helper = nullptr;
    Type* alias_of = nullptr; // strong alias, "type T"
    bool sealed = false;
    bool raw_interface = false; // declared under $INTERFACES CORBA, without reference counting
    // An old-style object is a record with inheritance. Its table pointer is
    // an ordinary field of the first type that needs one.
    bool object_type = false, has_vmt = false;
    bool defining = false; // members are still being declared
    Vec<Symbol*> fields; // instance fields or enumeration labels in declaration order
    Vec<Routine*> methods, slots;
    bool publishes = false; // $M+, for the class or an ancestor
    Vec<Symbol*> published; // members in declaration order
    Vec<Type*> interfaces; // listed by a class
    struct Resolution { Type* iface; String method; At target; };
    struct Delegation { Type* iface; Symbol* property; };
    Vec<Resolution> resolutions; // procedure IFoo.Method = Target
    Vec<Delegation> delegations; // property ... implements IFoo
    Symbol* default_prop = nullptr;
    Vec<Param> params; // procvars
    Type* result = nullptr;
    bool of_object = false;
    bool reference = false; // counted closure, "reference to function"
    bool nested = false; // a routine and the frame around it
    bool late = false; // created while binding a routine body
    // ByteBool, WordBool and LongBool hold any integer and are true unless it
    // is zero. Storing a truth value sets every bit.
    bool wide_bool() const { return kind == Kind::Bool && !uns; }
    bool plain_code() const { return !of_object && !nested && !reference; }
    Convention convention = Convention::Default;
    bool has_helpers = false;
    // Managed slots require initialization and finalization. Interface
    // release is special because it can synchronously run user code.
    bool managed = false, releases_interfaces = false;
    bool custom_lifetime = false; // contains a record with an operator such as Initialize
    u32 class_id = 0, class_count = 0;
    u32 completed_at = 0; // forward class/interface completion in declaration order
    String tag; // C++ struct tag
    String objc_name;
    String guid;
    // The text that identifies it. Interfaces with the same GUID share one.
    String interface_id() const {
        if (guid.empty()) return tag + "_id";
        String id = "ps_iid_";
        for (char ch : guid)
            if (raw_interface && !(ch >= '0' && ch <= '9') && !(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z'))
                id += "_" + std::to_string(u8(ch)) + "_";
            else if (ch != '{' && ch != '}') id += ch == '-' ? '_' : ch >= 'a' && ch <= 'z' && !raw_interface ? char(ch - 32) : ch;
        return id;
    }
    String class_table() const { return "((PsVmt*)&" + tag + "_vmt)"; }
    bool ordinal() const { return kind == Kind::Int || kind == Kind::Bool || kind == Kind::Char || kind == Kind::Enum; }
    bool real() const { return kind == Kind::Float; }
    bool str() const { return kind == Kind::String || kind == Kind::ShortString; }
    bool characters() const { return (kind == Kind::Pointer || kind == Kind::Array) && base && base->kind == Kind::Char; }
    bool text() const { return str() || kind == Kind::Char || characters(); }
    bool wide_text() const { return wide || (base && base->kind == Kind::Char && base->wide); }
    bool array() const { return kind == Kind::Array || kind == Kind::Dynamic || kind == Kind::Open; }
    bool operator_operand() const { return kind == Kind::Record || kind == Kind::Array; }
    bool record_receiver() const { return kind == Kind::Record || (kind == Kind::Helper && !base->pointer() && base->kind != Kind::Interface); }
    bool handle() const { return kind == Kind::Class || kind == Kind::ClassRef || kind == Kind::Interface; }
    // Next type searched for a member after this one.
    Type* ancestor() const {
        if (kind == Kind::Helper) return parent_helper ? parent_helper : base;
        return handle() || object_type ? base : nullptr;
    }
    bool pointer() const { return kind == Kind::Pointer || kind == Kind::Class || kind == Kind::ClassRef || kind == Kind::Nil; }
    void refresh_cpp();
    Symbol* member(const String& name) const;
};

namespace generic {
struct Argument {
    Type* type = nullptr;
    Expr value = {}; // constant argument
    bool constant = false;
};
struct Instance {
    Generic* declaration = nullptr;
    Vec<Argument> arguments;
    Names names;
    Scope* scope = nullptr; // parameters, and the generic's own name for this instance
    Symbol* self = nullptr;
    Routine* routine = nullptr;
    void identify(Type* type);
};
}

struct Generic {
    struct Parameter { At at; Range constraint; bool constant; };
    // A method body, or the implementation of a routine declared earlier.
    struct Definition { Range tokens; Scope* scope; u32 limit; bool class_method; };
    Generic();
    ~Generic();
    At at = nullptr;
    Module* module = nullptr;
    Scope* scope = nullptr;
    Symbol* binding = nullptr;
    u32 limit = 0;
    Vec<Parameter> parameters;
    Range body;
    bool forward = false; // "class;", completed by a later declaration
    bool routine = false, header = false, class_method = false;
    Vec<Definition> definitions;
    Vec<Unique<generic::Instance>> instances;
    Generic* by_arity(usize count);
};
String generic_name(const String& name);

inline bool Expr::writable_argument(Type* formal) const {
    return writable() || (writable_view && formal->kind == Kind::Open);
}

// Automatic C++ destruction suffices for one slot, or when release cannot
// run Pascal code. Fixed arrays contain a sequence of slots in index order.
struct FinalizationOrder {
    bool any = false, multiple = false, observable = false;
    void add(Type* t) {
        if (!t->managed) return;
        multiple |= any || t->kind == Kind::Array;
        observable |= t->releases_interfaces || t->custom_lifetime;
        any = true;
    }
    bool required() const { return multiple && observable; }
};

inline bool Expr::is_constant() const {
    return !is_type && (constant || real || literal || static_value || type->kind == Kind::Nil);
}

// Bracketed lists are also used for open arrays, where duplicates are valid.
// Diagnose repeated members only when the list is consumed as a set.
inline Type* Expr::set_base(Type* raw_set) const {
    if (duplicate_element) error(*duplicate_element, "duplicate set element");
    return type == raw_set ? set_element : type->base;
}

inline bool compatible_ordinal(Type* a, Type* b) {
    if (!a->ordinal() || a->kind != b->kind) return false;
    return a->kind != Kind::Enum || a == b || (a->members && a->members == b->members);
}

// Var parameters alias their caller's storage. Equal byte counts alone
// cannot establish type identity (e.g. Single, Integer and Cardinal).
bool same_storage(Type* a, Type* b);
bool inherits(Type* source, Type* target, u32 limit = UINT32_MAX);
bool implements(Type* t, Type* iface, u32 limit = UINT32_MAX);
bool character_array(const Type* t);
// Old-style objects convert to an ancestor by value, reference and pointer.
inline bool object_upcast(Type* source, Type* target) {
    if (source->kind == Kind::Pointer && target->kind == Kind::Pointer) source = source->base, target = target->base;
    return source && target && source->object_type && target->object_type && inherits(source, target);
}
Routine* callback_target(const Expr& arg, Type* t);
// Outside of Delphi mode a routine variable passed as a Pointer is not called.
inline bool passes_address(const Expr& e, Type* pointer, Type* t, bool delphi) {
    return t == pointer && !delphi && e.type->kind == Kind::Proc && e.type->plain_code() && !e.bare_routine();
}

// Typed values such as High(Cardinal) retain their declared width.
inline Expr ordinal_value(Type* t, i64 value, bool literal = true) {
    String code;
    if (t->kind == Kind::Bool && !t->wide_bool()) code = value ? "true" : "false";
    else code = "((" + t->cpp + ")" + std::to_string(u64(value)) + "ULL)";
    Expr e(t, std::move(code));
    e.constant = e.demand.constant = true;
    e.unsigned_bits = t->uns;
    e.literal = literal;
    e.value = value;
    return e;
}

struct Routine {
    At at = nullptr;
    String name, cpp;
    String operation; // canonical Pascal operator, stored in the owner's member scope
    String operator_result; // optional named result in an ObjFPC operator header
    Type* owner = nullptr;
    Type* result = nullptr;
    Vec<Param> params;
    Scope* scope = nullptr;
    Symbol* sym = nullptr;
    Range body;
    // The declaration alone and with its body. These decide what to rebuild.
    Range header, source;
    u32 order = UINT32_MAX; // position among the program's routines
    bool late = false; // only a routine body asked for this specialization
    u32 binding_limit = UINT32_MAX;
    String external_name, library;
    int slot = -1;
    bool constructor = false, destructor = false, class_method = false, is_static = false;
    bool is_virtual = false, is_override = false, abstract = false, is_overload = false;
    bool external = false, forward = false, varargs = false;
    bool lifetime = false; // an operator that values of its record call implicitly
    Convention convention = Convention::Default;
    bool nested = false, main = false, no_return = false;
    bool inline_hint = false, no_inline = false, initializer_ref = false;
    bool implementation_only = false;
    bool accessor_body = false;
    bool saved_selector = false;
    generic::Instance* instance = nullptr; // specialized routine, named by its own scope
    bool io_check = false; // a library routine that can set IOResult
    bool class_init = false; // class constructor or destructor, run by its unit
    unsigned specialization_depth = 0;
    unsigned locals = 0;
    Vec<Routine*> children;
    Routine* parent = nullptr;
    bool anonymous = false;
    Vec<Symbol*> outer; // enclosing storage used by this routine or a child
    Vec<Symbol*> boxed; // own storage that outlives the frame through a closure
    Vec<String> held; // interfaces that expressions keep until it returns
    Vec<Routine*> boxes; // enclosing routines whose box is needed here
    Vec<Symbol*> captures; // storage referenced from this frame's methods
    bool needs_parent = false;
    bool accessor_candidate() const {
        if (!body || nested || is_virtual || constructor || destructor || no_inline ||
            initializer_ref || inline_hint || !(result->ordinal() || result->pointer() || result->real())) return false;
        for (auto& p : params)
            if (p.pass == Pass::Out || !(p.type->ordinal() || p.type->pointer() || p.type->real())) return false;
        return true;
    }
    bool saves_selector() const {
        return inline_hint && !no_inline && !owner && (result->ordinal() || result->real());
    }
    bool share_body() const {
        return (inline_hint || accessor_body) && !no_inline && !lifetime && !initializer_ref && !nested && !is_virtual && body;
    }
    bool local_prototype() const { return implementation_only && !external && !initializer_ref; }
};

struct Scope {
    bool members() const { return owner && owner->members == this; }
    Scope* parent = nullptr;
    Module* module = nullptr;
    Routine* routine = nullptr;
    Type* owner = nullptr;
    StringMap<Symbol*> names;
    Vec<Symbol*> vars;
    Vec<Module*> uses;
    struct Helper { Type* type; u32 declared_at; };
    Vec<Helper> helpers;
    Visibility visibility = Visibility::Public;
    Symbol* local(const String& name, u32 limit = UINT32_MAX) const;
    Symbol* type(const String& name, usize arity, u32 limit, bool qualified = false) const;
    Scope* unit(const String& name) const;
    Symbol* qualified(const String& name, u32 limit = UINT32_MAX) const;
    Symbol* lookup(const String& name, u32 limit = UINT32_MAX,
                   Vec<Symbol*>* candidates = nullptr, bool qualified = false) const;
    Type* helper(Type* extended, u32 limit) const;
    Symbol* member(Type* receiver, const String& name, u32 limit = UINT32_MAX) const;
    bool accessible(Symbol* sym, Type* receiver, Type* accessor = nullptr) const;
    void require_access(Symbol* sym, At at, Type* accessor = nullptr, Type* receiver = nullptr) const;
    Symbol* visible_member(Type* receiver, const String& name) const;
    [[noreturn]] void unknown(At id, Type* receiver = nullptr, bool qualified = false, u32 limit = UINT32_MAX) const;
};

// Whether a call has no continuation, by directive or because the body raises first.
bool never_returns(const Routine* r);
inline Routine* Symbol::frame() const { return scope && !scope->members() ? scope->routine : nullptr; }
inline String Symbol::box_reference() const { return "auto& " + cpp + "=" + frame()->cpp + "_box->" + cpp + ";"; }

String display_type(const Type* t);
String guid_text(StringView text); // in lower case, or empty if it is no GUID
String guid_bytes(const String& guid);
bool owns_storage(const Symbol* v);

// The tokens of a unit behind the first conditional that the parser still has
// to decide. They move to the unit's own once it has.
struct Undecided {
    Vec<Token> rest;
    usize next = 0; // the first one that has not moved
    usize filled = 0; // where it goes
    bool choosing = false; // between the parts of a conditional
    Defines symbols; // those that a conditional can change
};

struct Module : Names {
    String path, name;
    String title = "Program"; // its name as written
    Vec<Token> tokens;
    Vec<Unique<Conditional>> conditionals;
    Unique<Undecided> undecided; // while some of these remain
    Vec<String> unit_dirs; // that its own directives add
    Scope* exports = nullptr;
    Scope* impl = nullptr;
    Vec<Module*> dependencies;
    Vec<Type*> type_uses; // canonical types used without a declaration, e.g. a specialization
    Vec<Type*> class_tests;
    Range initialization, finalization;
    Vec<Routine*> class_inits;
    Vec<Range> routines; // each routine implementation in source order
    struct Export { Range range; const Lexeme* name; };
    Vec<Export> exported; // headers of the interface's own routines
    At implementation = nullptr;
    bool program = false, builtin = false, loading = false, visited = false;
    usize group = 0;
};

struct Builtins {
    Type *nothing, *untyped, *nil, *boolean, *ch, *wch, *str, *wide, *ptr, *pchar, *pwide;
    Type *i8, *u8, *i16, *u16, *i32, *u32, *i64, *u64, *single, *dbl, *extended, *currency;
    Type *object, *metaclass, *vararg, *set, *text_file, *binary_file, *pending_type;
    Type *variant;
    Type *guid, *iinterface; // from the source of System
};

// What the compiler works on at the moment. Binding a routine or a
// specialization can start in the middle of another.
struct Context {
    Module* active_module = nullptr;
    Names* names = nullptr; // set inside a routine or specialization
    Vec<Routine*>* inline_uses = nullptr; // where to record the routines that the text refers to
    u32 current_order = UINT32_MAX; // of the routine
    unsigned method_depth = 0; // of nested specializations that it belongs to
    int temporary = 0;
};
// Returns to the same work at the end of a block.
struct Scoped : Context {
    Context& c;
    explicit Scoped(Context& context) : Context(context), c(context) {}
    ~Scoped() { c = *this; }
    Scoped(const Scoped&) = delete;
};

struct Compiler : Context {
    const Options& options;
    Scanner scanner;
    Unique<Preload> preload;
    Vec<Resource> resources;
    Builtins b{};
    Scope system;
    Vec<Unique<Token>> synthetics;
    Vec<Unique<DefaultArgument>> default_values;
    Vec<Unique<Vec<Symbol*>>> overload_sets;
    Vec<Unique<Type>> types;
    Vec<Unique<Generic>> generics;
    Vec<generic::Instance*> pending_generics;
    unsigned specialization_depth = 0;
    usize prepared_types = 0;
    Vec<Unique<Symbol>> symbols;
    u32 declaration_order = 0;
    bool generic_routines = false; // skip the extra lookups of programs without any
    UnorderedSet<String> scalar_operators; // those declared without a record or array operand
    bool frozen_order = false; // replaying a generic at its original position
    bool trial = false; // specializing an unused generic only to check it
    u32 binding_limit() const { return declaration_order; }
    Vec<Unique<Scope>> scopes;
    Vec<Unique<Routine>> routines;
    Vec<Unique<Module>> modules;
    StringMap<Module*> units;
    Vec<Module*> order;
    Vec<Routine*> functions;
    bool split_units = false, import_accessors = false;
    // Classes can appear after the others have been numbered. Tests then
    // look for the nearest numbered ancestor.
    bool dynamic_classes = false;
    Groups* groups = nullptr;
    // Storage and class constructors of specializations that a routine body
    // asked for. Several objects can define identical copies.
    Vec<Symbol*> late_variables;
    Vec<Routine*> late_class_inits;
    Type* use_type(Type* t) {
        if (active_module) active_module->type_uses.push_back(t);
        return t;
    }
    void reference(Routine* r) {
        if (!r) return;
        if (inline_uses) inline_uses->push_back(r);
        else r->initializer_ref = true;
    }
    Vec<Vec<Token>> condition_operands;
    int serial = 0;
    explicit Compiler(const Options& o);
    ~Compiler();
    String fresh(StringView prefix = "p") { return String(prefix) + std::to_string(++serial); }
    At synthetic(String name);
    Scope* scope(Scope* parent, Module* m = nullptr);
    Symbol* define(Scope* s, At name, Role role, Type* type, String as = {});
    Type* type(Kind k, At at = nullptr, String cpp = {});
    generic::Instance* instantiate(Generic* generic, Vec<generic::Argument> arguments, At at);
    String type_key(const Type* t) const;
    Type* value_type(const Expr& e) const;
    Type* pointer(Type* base, bool pointer_math = false);
    Type* meta(Type* base);
    Type* integer(int bytes, bool uns);
    // Static storage for a counted literal. The name depends on its contents,
    // so equal literals share one definition and edits do not rename others.
    StringMap<String> literals;
    String literal(StringView text);
    String literal(const Vec<u16>& units);
    Expr text(const String& s);
    Expr integer_literal(At at, __int128 value, bool unsigned_bits = false);
    Type* array(Kind k, Type* base, i64 lo = 0, i64 hi = -1);
    Type* set_type(Type* base, i64 lo, i64 hi, At at);
    Routine* routine(At at);
    void open_routine(Scope* enclosing, Routine* r);
    Routine* declare(Scope* s, Routine* r, bool header, bool omitted_result = false);
    void setup();
    void setup_objects();
    Expr guid_value(const String& guid);
    Expr interface_value(Type* iface, At at);
    String read_property(Type* owner, const String& self, Symbol* prop, Type* as);
    void setup_platform();
    struct TypeInfo { String declaration, definition; };
    StringMap<TypeInfo> type_infos;
    Optional<Expr> type_info(Type* t);
    String type_cell(Type* t);
    String emit_type_infos(InitList<StringView> texts) const;
    bool describes_classes() const;
    String class_info(Type* t, const String& linkage);
    void prepare_types();
    void define_specialization(Parser& p);
    void complete_forward(Generic* declaration);
    bool try_generic(Generic* declaration);
    void prepare_generics();
    void number_classes();
    String emit_types(const UnorderedSet<Type*>* selected, usize known);
    String emit_vtables(usize begin, usize end);
    String class_test(Type* t);
    String emit_resources();
    void emit_startup(String& out, const String& run);
    String signature(Routine* r, bool names = true);
    String prototype(Routine* r);
    String emit_routine(Routine* r);
    String boxes(Routine* r);
    String closure(Routine* r, Type* t, bool plain);
    String emit_late_storage();
    String emit_scope(Scope* s, bool global);
    static String start_variable(const Symbol* v);
    static String finish_variable(const Symbol* v);
    String import_scope(Scope* s, const Mentions& used);
    Module* load(const String& path, const String& builtin = {});
    void load_variants(Module* m);
    bool uses_variants() const;
    void implementation(Module* m);
    void visit(Module* m);
};

// Declares names at an earlier position of the binding order.
struct FrozenOrder {
    Compiler& c;
    u32 order = c.declaration_order;
    bool frozen = c.frozen_order;
    FrozenOrder(Compiler& compiler, u32 limit) : c(compiler) {
        if (limit == UINT32_MAX) return;
        c.declaration_order = limit;
        c.frozen_order = true;
    }
    ~FrozenOrder() { c.declaration_order = order, c.frozen_order = frozen; }
};

// A trial specialization discards its errors, as another argument could avoid
// them. Within this scope an error does not depend on the arguments.
struct Independent {
    unsigned depth = Quiet::depth;
    explicit Independent(const Compiler& c, bool applies = true) { if (c.trial && applies) Quiet::depth = 0; }
    ~Independent() { Quiet::depth = depth; }
};

struct LocalNames : Names {
    Compiler& c;
    Names* outer;
    LocalNames(Compiler& compiler, String text) : c(compiler), outer(c.names) {
        prefix = std::move(text);
        c.names = this;
    }
    ~LocalNames() { c.names = outer; }
};

struct Parser {
    Compiler& c;
    Builtins& b;
    Scope* scope;
    Routine* proc;
    At pos;
    At end;
    u32 binding_limit = UINT32_MAX;
    bool constant_context = false;
    Vec<StorageUse>* uses_in_statement = nullptr;
    void access(const Expr& e, Access mode) {
        if (!e.use || !uses_in_statement) return;
        auto& use = (*uses_in_statement)[e.use - 1];
        if (mode == Access::Write || mode == Access::Address) {
            // Forming a destination does not read it. Its new value only
            // becomes available after binding the RHS or the actuals.
            use.mode = Access::Unevaluated;
            uses_in_statement->push_back({use.symbol, use.at, mode});
        } else use.mode = mode;
    }
    void intrinsic_access(const String& name, const Vec<Expr>& args);
    struct PreparedCall { String prefix, value; Demand demand; };
    Vec<PreparedCall> prepared_calls;
    // A scalar wrapper around a saved argument still uses its prepared
    // value. Lower both paths here, before the enclosing expression decides
    // which path to emit. Only one is evaluated in the resulting program.
    template<class Lower> Expr prepared_unary(Expr operand, Lower lower) {
        u32 id = operand.prepared_call;
        operand.prepared_call = 0;
        Expr alternate = operand;
        alternate.code = std::move(prepared_calls[id - 1].value);
        alternate.demand = prepared_calls[id - 1].demand;
        if (alternate.demand.selector) alternate.effect = false;
        alternate.demand.selector = operand.demand.selector = false;
        Expr prepared = lower(std::move(alternate));
        Expr normal = lower(std::move(operand));
        prepared_calls[id - 1].value = std::move(prepared.code);
        prepared_calls[id - 1].demand = prepared.demand;
        normal.prepared_call = id;
        return normal;
    }
    struct WithReceiver { Scope* scope; Expr value; };
    Vec<WithReceiver> withs;
    Vec<Pair<Type*, Scope*>>* pending_pointers = nullptr;
    Parser(Compiler& c, Scope* s, At p, At e = nullptr)
        : c(c), b(c.b), scope(s), proc(s ? s->routine : nullptr), pos(p), end(e) {}
    Parser(Compiler& c, Scope* s, Range range) : Parser(c, s, range.begin, range.end) {}
    bool done() const { return (end && pos >= end) || pos->kind == TK::End; }
    StringView peek(int n = 0) const { return (end && pos + n >= end) ? StringView() : StringView(pos[n].text()); }
    bool is(StringView x) const { return !done() && pos->kind != TK::Text && !pos->escaped && pos->text() == x; }
    bool take(StringView x) { if (!is(x)) return false; ++pos; return true; }
    At next() { if (done()) fail("unexpected end of input"); return pos++; }
    At expect(StringView x) { if (!is(x)) fail("expected '" + String(x) + "'"); return pos++; }
    At ident() { if (done() || pos->kind != TK::Id) fail("expected identifier"); return pos++; }
    [[noreturn]] void fail(const String& message) const { error(*pos, message); }
    // Decide the conditionals in the next declaration or list item.
    void settle();
    void decide(At directive);
    void advance(ConditionOperands* operands);
    String fresh(StringView prefix = "p") { return String(prefix) + std::to_string(++c.temporary); }
    void uses();
    Scope* unit_qualifier(At first);
    void declarations(bool interface_only = false);
    Type* parse_type(At named = nullptr);
    generic::Instance* instance = nullptr; // specialization replayed by this parser
    Vec<Generic::Parameter> generic_parameters();
    Vec<generic::Argument> generic_arguments(Generic* declaration);
    void generic_routine(At start, At name, Type* owner, bool header, bool class_method);
    usize generic_arity(bool strict = false) const;
    bool skip_routine(bool header);
    Expr specialized_routine(Symbol* first, At at);
    Optional<Expr> deduced_routine(Symbol* first, const Vec<Expr>& args, At at);
    Expr overload_set(Vec<Symbol*> found, At at);
    unsigned generic_depth = 0;
    bool pending_angle = false;
    Type* real_constant_type(X87Bits v);
    bool overloadable(const String& op, const Type* a, const Type* b) const {
        return a->operator_operand() || b->operator_operand() || (!c.scalar_operators.empty() && c.scalar_operators.contains(op));
    }
    Type* specialization(Type* type, At at, bool explicit_specialize = false);
    Vec<Param> parameters(StringView close = ")");
    void parse_routine(bool header, Type* owner = nullptr, bool class_method = false);
    void routine_header(At keyword, At name, At rest, Type* owner, bool header, bool class_method, generic::Instance* specialized);
    Range capture_body();
    i64 ordinal();
    Expr expression(int min_precedence = 0, Type* expected = nullptr, Designator context = Designator::Value);
    Expr primary(Type* expected = nullptr);
    Expr anonymous(At keyword);
    Expr postfix(Expr e, Type* expected = nullptr, Designator context = Designator::Value);
    Expr lookup(At name);
    Expr generic_member(const Expr* base, Symbol* found, At name);
    Symbol* find_generic(At name, Type* receiver = nullptr) const;
    Expr field(Expr base, At name, bool type_query = false);
    Expr call(Expr callee, Vec<Expr> args);
    Optional<Expr> operator_call(At at, StringView operation, Vec<Expr> args, Type* target = nullptr);
    String capture(String& prefix, const Expr& e, Type* t, const String& value, bool ref = false);
    Expr project(Expr e, Vec<Expr> operands, Vec<String> names);
    String sequenced(const String& prefix, const String& code) const;
    Expr unary(At op, Expr value);
    Expr binary(At op, Expr left, Expr right);
    Expr concatenate(Expr left, Expr right, Type* t);
    Expr intrinsic(const String& name, Vec<Expr> args, At at = nullptr);
    Expr convert(Expr e, Type* t, bool cast = false);
    Expr variant_argument(Expr e);
    Expr initialize(Type* t);
    Expr constant_value(Type* expected = nullptr);
    Assignment assignment(Expr dest, Expr value);
    Expr hold(Expr e);
    String statement_list();
    String routine_body();
    String emit_call(Routine* r, Expr callee, const Vec<String>& args);
};

// A case statement and a case expression parse identical label lists.
struct CaseLabels {
    Parser& p;
    Expr selector;
    String value;
    OrderedMap<u64, u64> ordinals;
    OrderedMap<String, String> strings;
    explicit CaseLabels(Parser& parser);
    Vec<Expr> patterns(bool* matches = nullptr);
    static String capture(const String& name, const Expr& selector);
    static String test(const String& name, const Vec<Expr>& patterns);
    bool finished() const;
    bool exhaustive() const;
};

Type* signature_type(Parser& p);
Convention routine_convention(Parser& p);
i64 type_bytes(Type* t);
i64 delphi_stride(Type* t);
bool renamed(const Type* a, const Type* b);
bool same_parameter_types(const Vec<Param>& a, const Vec<Param>& b);
bool matching(const Vec<Param>& a, const Vec<Param>& b);

// What the binder needs to know about a built-in routine, which has no formal
// parameters to tell. The masks have a bit for each argument, and the last
// one also stands for those after it.
struct BuiltinFacts {
    bool takes_type = false; // accepts a type in place of a value
    bool type_only = false;  // does not evaluate its argument
    bool extent = false;     // does not either, if the type has a fixed length
    bool unary = false;      // applies to a scheduled call's result
    enum : u8 { Keep, Text, Real } variant = Keep; // how to read one
    u8 writes = 0, updates = 0;
    u8 addresses = 0; // accessed in a way that can initialize the storage
    static bool has(u8 mask, usize i) { return mask >> min(i, usize{7}) & 1; }
};
const BuiltinFacts* builtin_facts(StringView name); // null if there is no such routine
String param_type(const Param& p);
String unit_id(const Module* m);
// The frame through which one routine reaches another nested routine.
String nested_frame(Routine* caller, Routine* target, At at);
String quoted(StringView s);
String wide_literal(const Vec<u16>& units);
Vec<u16> utf16_literal(StringView s);
StringView library_unit(StringView name);
StringView library_name(StringView name);
StringView runtime();
StringView image_runtime();
StringView variant_runtime();

} // namespace Ftl::Pascal
