// MIT License, see LICENSE
#pragma once

#include "pascal/code.h"
#include "pascal/scanner.h"
#include "pascal/order.h"
#include "pascal/schedule.h"

#include <deque>

namespace Ftl::Pascal {

struct Module;
struct Scope;
struct Type;
struct Symbol;
struct Routine;
struct Compiler;
struct Groups;
class Preload;

// Match whole identifiers in generated code.
bool mentions(StringView code, StringView name);

// Unit-level identifiers referenced by generated code.
class Mentions {
    UnorderedSet<StringView> names;

public:
    void scan(StringView text);
    // Names outside the units' own namespace are not tracked.
    bool contains(StringView name) const { return !name.starts_with("u") || names.contains(name); }
    const UnorderedSet<StringView>& all() const { return names; }
};

// The Pascal source line in effect at the end of generated text.
struct Lines {
    const String* file = nullptr;
    u32 line = 0; // 0 if only the file is known
    void move(String& out, const Token* at);
    void skip(StringView text); // account for text without markers of its own
};

// An argument for a PsObject* parameter. Class pointers convert implicitly.
struct Expr;
Code object(const Expr& e);

struct Parser;
namespace body { struct Statement; }
struct DefaultArgument;
struct Generic;
namespace generic { struct Instance; }
using At = const Token*;
struct Range {
    At begin = nullptr;
    At end = nullptr; // exclusive
    explicit operator bool() const { return begin != nullptr; }
};

// Number names per unit, routine or specialization for stable linkage across objects.
struct Names {
    String prefix;
    unsigned symbols = 0, routines = 0;
    StringMap<unsigned> types;
};

enum class Kind : u8 {
    Void, Untyped, Int, Bool, Char, Float, Enum, String, ShortString, Pointer,
    Record, Class, ClassRef, Interface, Array, Dynamic, Open, Set, Proc, Opaque, Nil, Forward, Helper,
    Generic, Variant, TextFile, BinaryFile
};
constexpr u16 cp_utf8 = 65001, cp_none = 65535;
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
enum class Designator : u8 { Value, Target, TypeOf, TypeQuery };

struct Param {
    At at = nullptr;
    String name;
    Type* type = nullptr;
    Pass pass = Pass::Value;
    const DefaultArgument* def = nullptr;
    bool cpp_reference() const;
};

struct PrintFormat;
struct ExprDetails {
    Code receiver = nullptr;
    Vec<Expr> items; // constructor elements, property indices or the two Slice operands
    Shared<const PrintFormat> format;
};

// Expressions move often and few have these details. Keep them behind one
// pointer, which is null while all of them have their default values.
class ExprRest {
    Unique<ExprDetails> details;
    static const ExprDetails none;

public:
    ExprRest() = default;
    ExprRest(const ExprRest& x);
    ExprRest(ExprRest&&) = default;
    ExprRest& operator=(ExprRest x) noexcept { details.swap(x.details); return *this; }
    const ExprDetails* operator->() const { return details ? details.get() : &none; }
    ExprDetails& edit();
};

// Keep the trivially copyable expression data together. The parser moves
// it as a block and transfers the two owning fields separately.
struct ExprInfo {
    Type* type = nullptr;
    At origin = nullptr;
    Code code = nullptr; // a type or an unfinished expression can have none
    Routine* closure = nullptr; // anonymous routine, not yet converted to a callable value
    Symbol* sym = nullptr;
    Symbol* storage = nullptr; // fixed offset within this declaration, also retained by @
    Symbol* generic = nullptr; // generic routine with inferred type arguments
    u32 prepared_call = 0; // 1-based index into the current parser's saved argument plans
    u32 use = 0; // direct storage operand in the current statement, one-based
    i64 value = 0;
    Optional<X87Bits> real;
    Type* owner = nullptr;
    const Vec<Symbol*>* candidates = nullptr; // only when overloads span lexical scopes
    Type* set_element = nullptr; // inferred ordinal type, untyped for mixed open-array constructors
    At duplicate_element = nullptr;
    Demand demand;
    u8 packed_bits = 0; // a bit field is assignable but has no address
    // Only scalar loads, casts and simple scalar operations propagate cost estimates.
    u8 accessor_cost = 255;
    bool accessor_projection : 1 = false;
    bool lvalue : 1 = false;
    bool property_field : 1 = false; // @ can address a field-backed getter, including through parentheses
    bool readonly : 1 = false;
    bool writable_view : 1 = false; // Slice elements are writable, the descriptor is read-only
    bool invoked : 1 = false; // top-level call expression
    bool releases : 1 = false; // a new value whose release can run user code
    bool static_value : 1 = false; // constant, but not necessarily folded (sets, pointers)
    bool numeric_address : 1 = false; // value is a known address, including nil
    bool constant : 1 = false; // known integer/ordinal
    bool unsigned_bits : 1 = false; // signedness of the full constant before narrowing its inferred type
    bool explicit_ordinal : 1 = false; // force the full range of the cast type in Delphi integer arithmetic
    bool terminates : 1 = false; // a direct call with no normal continuation
    bool literal : 1 = false, nonnegative : 1 = false, typed_text : 1 = false;
    bool byte_literal : 1 = false; // a string token, distinct from a folded concatenation
    bool is_type : 1 = false;
    bool kept : 1 = false; // part of a temporary that lives until the routine returns
    bool receiver_value : 1 = false; // the receiver is a temporary that is passed by address
    bool nil_receiver : 1 = false;
    bool inherited : 1 = false;
    bool bound_routine : 1 = false;
    bool indexed_accessor : 1 = false;
    bool type_receiver : 1 = false;
    bool array_constructor : 1 = false; // plain [a,b] can still bind as an open array
    bool address : 1 = false, untyped_address : 1 = false, address_literal : 1 = false;
    bool slice : 1 = false;
};

static_assert(std::is_trivially_copyable_v<ExprInfo>);

struct Expr : ExprInfo {
    String text; // literal bytes, or a full bitmap for a constant set constructor
    ExprRest rest;
    Expr() = default;
    Expr(Type* t, cpp::Piece c, bool lv = false) { type = t; code = c.code; lvalue = lv; }
    unsigned scalar_cost() const { return is_constant() ? 0 : accessor_cost; }
    bool acts() const; // whether evaluating it has an effect, see Fact::Acts
    Code target() const { return cpp::written(code); }
    bool writable() const { return lvalue && !is_type && !readonly; }
    bool writable_bits() const { return packed_bits && !is_type && !readonly; }
    bool writable_argument(Type* formal) const;
    bool is_constant() const;
    bool bare_routine() const { return address && !untyped_address; }
    Type* set_base(Type* raw_set) const;
};

// An expression that outlives the routine in which it was bound.
struct Stored : Expr {
    Stored() = default;
    Stored(Expr e);
};

// Width and precision can have side effects. Schedule them with the value and destination.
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
};

struct DefaultArgument {
    // Forward declarations compare the original constant, even when two
    // different constants would round to the same parameter value.
    Stored source, value;
};

struct Property {
    // Track access rights per accessor because subclasses can override either one.
    struct Accessor {
        Type* owner = nullptr;
        Vec<Symbol*> path;
        bool empty() const { return path.empty(); }
    };
    Accessor reader, writer;
    // Published property metadata for streaming.
    struct Streaming {
        Accessor stored;
        bool always = true; // constant stored flag when no accessor is present
        Optional<i32> initial;
    } streaming;
    Vec<Param> indices;
    Unique<Stored> fixed_index; // index directive, independent of explicit [] parameters
    bool default_property = false;
    bool class_member = false; // usable without an instance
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
    Unique<Stored> value; // constant value or read expression for untyped storage
    String init;
    bool boxed = false; // captured in the routine's shared box
    // A pointer, reference or nested routine can modify this variable.
    mutable bool exposed = false;
    mutable u32 cxx_name = 0; // assigned and read by the C++ frontend only
    bool confined() const;
    String box_reference() const;
    bool absolute = false;
    Symbol* absolute_target = nullptr;
    bool referenced = false;
    bool threadvar = false, typed_const = false, readonly = false;
    Visibility visibility = Visibility::Public;
    String external_name, library;
    Unique<Property> property;
    bool extends_overloads = false;
    int variant = -1; // index into the type's arms, -1 for regular fields
    String field_path() const;
    // Static members of local types have global storage, outside the routine's frame.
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
    At declared = nullptr; // type name token, if named
    String name, cpp; // folded Pascal name and complete C++ type spelling
    Type* base = nullptr; // pointee, element, ordinal base, parent, or instance type
    Type* index = nullptr; // declared ordinal type of a fixed array's index
    Type* meta = nullptr; // class of this class
    i64 low = 0, high = 0;
    i64 bytes = 0;
    int first_bit = 0; // lowest ordinal represented in set storage
    u16 code_page = 0; // 0 selects the default system code page
    u8 element_bits = 0; // zero for individually addressable elements
    bool uns = false, packed = false, wide = false, extended = false;
    bool currency = false; // Float with four fixed decimals, stored as an integer
    bool pointer_math = false; // retained from the ^T declaration, independent of the current switch
    int alignment = 8;
    Scope* members = nullptr;
    struct Arm {
        int parent;
        String member; // named union member for a group of fields
    };
    Vec<Arm> arms;
    template<class Visit> void visit_arm(int index, const Visit& visit) const {
        const Arm& arm = arms[index];
        if (arm.parent >= 0) visit_arm(arm.parent, visit);
        if (!arm.member.empty()) visit(arm.member);
    }
    Type* parent_helper = nullptr;
    Type* alias_of = nullptr; // strong alias, "type T"
    bool sealed = false;
    bool raw_interface = false; // declared under $INTERFACES CORBA, without reference counting
    // The first old-style object in a hierarchy that needs a vtable declares its pointer.
    bool object_type = false, has_vmt = false;
    bool defining = false; // members are still being declared
    Vec<Symbol*> fields; // instance fields or enumeration labels in declaration order
    Vec<Routine*> methods, slots;
    bool publishes = false; // $M+, for the class or an ancestor
    u8 rtti = 0; // effective field and property visibility, including inherited settings
    Vec<Symbol*> reflected; // published and extended RTTI members in declaration order
    Vec<Type*> interfaces; // interfaces listed in the class declaration
    struct Resolution { Type* iface; String method; At target; };
    struct Delegation { Type* iface; Symbol* property; };
    Vec<Resolution> resolutions; // procedure IFoo.Method = Target
    Vec<Delegation> delegations; // property ... implements IFoo
    Symbol* default_prop = nullptr;
    Vec<Param> params; // procvars
    Type* result = nullptr;
    bool of_object = false;
    bool reference = false; // counted closure, "reference to function"
    bool nested = false; // routine with its enclosing frame
    bool recursive_proc = false; // the procedure signature refers back to its own type
    bool late = false; // created while binding a routine body
    // Boolean and Boolean8 store a byte but logical expressions can use C++ bool.
    bool native_bool() const { return kind == Kind::Bool && uns && bytes == 1; }
    // ByteBool, WordBool and LongBool treat any nonzero value as true.
    // Converting Boolean True sets all bits.
    bool wide_bool() const { return kind == Kind::Bool && !uns; }
    bool plain_code() const { return !of_object && !nested && !reference; }
    Type* proc_dependency() {
        Type* t = this;
        while (t->array() || (t->kind == Kind::Pointer && t->base)) t = t->base;
        return t->kind == Kind::Proc ? t : nullptr;
    }
    Convention convention = Convention::Default;
    bool has_helpers = false;
    // Managed slots require initialization and finalization. Interface
    // release is special because it can synchronously run user code.
    bool managed = false, releases_interfaces = false;
    bool needs_init = true; // includes unmanaged storage read by partial writes
    bool custom_lifetime = false; // contains a record with an operator such as Initialize
    u32 class_id = 0, class_count = 0;
    u32 completed_at = 0; // forward class/interface completion in declaration order
    String tag; // C++ struct tag
    String objc_name;
    String guid;
    // Interfaces with the same GUID share an identifier.
    String interface_id() const {
        if (guid.empty()) return tag + "_id";
        String id = "ps_iid_";
        for (char ch : guid)
            if (raw_interface && !(ch >= '0' && ch <= '9') && !(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z'))
                id += "_" + std::to_string(u8(ch)) + "_";
            else if (ch != '{' && ch != '}') id += ch == '-' ? '_' : ch >= 'a' && ch <= 'z' && !raw_interface ? char(ch - 32) : ch;
        return id;
    }
    String vmt() const { return "&" + tag + "_vmt"; }
    Code class_table() const;
    bool file() const { return kind == Kind::TextFile || kind == Kind::BinaryFile; }
    bool contains_file() const;
    // A QWord in the upper half of its range has a negative i64 bit pattern.
    __int128 wide_ordinal(i64 bits) const { return uns ? __int128(u64(bits)) : __int128(bits); }
    bool ordinal() const { return kind == Kind::Int || kind == Kind::Bool || kind == Kind::Char || kind == Kind::Enum; }
    bool real() const { return kind == Kind::Float; }
    bool byte_string() const { return kind == Kind::String && !wide; }
    bool wide_real() const { return real() && !currency && bytes == 8; }
    bool str() const { return kind == Kind::String || kind == Kind::ShortString; }
    bool characters() const { return (kind == Kind::Pointer || kind == Kind::Array) && !element_bits && base && base->kind == Kind::Char; }
    bool text() const { return str() || kind == Kind::Char || characters(); }
    bool wide_text() const { return wide || (base && base->kind == Kind::Char && base->wide); }
    bool array() const { return kind == Kind::Array || kind == Kind::Dynamic || kind == Kind::Open; }
    bool operator_operand() const { return kind == Kind::Record || kind == Kind::Array; }
    // Whether releasing a value can run Pascal code.
    bool observable() const { return custom_lifetime || releases_interfaces; }
    bool record_receiver() const { return kind == Kind::Record || (kind == Kind::Helper && base->by_address()); }
    // Only object and interface methods take a handle instead of the address of Self.
    bool by_address() const { return !handle(); }
    bool handle() const { return kind == Kind::Class || kind == Kind::ClassRef || kind == Kind::Interface; }
    // Next type in member lookup order.
    Type* ancestor() const {
        if (kind == Kind::Helper) return parent_helper ? parent_helper : base;
        return handle() || object_type ? base : nullptr;
    }
    bool pointer() const { return kind == Kind::Pointer || kind == Kind::Class || kind == Kind::ClassRef || kind == Kind::Nil; }
    // Whether a value can contain the address of a variable.
    bool points() const {
        if (kind == Kind::Pointer || kind == Kind::Proc) return true;
        if (kind == Kind::Array) return base->points();
        return kind == Kind::Record && std::ranges::any_of(fields, [](const Symbol* s) { return s->type->points(); });
    }
    void refresh_cpp();
    Symbol* member(const String& name) const;
};

namespace generic {
struct Argument {
    Type* type = nullptr;
    Stored value = {}; // constant argument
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
        observable |= t->observable();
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
bool same_storage(Type* a, Type* b, bool structural_arrays = false);
bool compatible_elements(Type* a, Type* b, bool structural_arrays);
bool inherits(Type* source, Type* target, u32 limit = UINT32_MAX);
bool implements(Type* t, Type* iface, u32 limit = UINT32_MAX);
bool character_array(const Type* t);
// Old-style objects convert to an ancestor by value, reference and pointer.
inline bool object_upcast(Type* source, Type* target) {
    if (source->kind == Kind::Pointer && target->kind == Kind::Pointer) source = source->base, target = target->base;
    return source && target && source->object_type && target->object_type && inherits(source, target);
}
Routine* callback_target(const Expr& arg, Type* t, bool cast = false);
// Without CLASSICPROCVARS a routine variable can supply a Pointer directly.
inline bool passes_address(const Expr& e, Type* pointer, Type* t, const Mode& mode) {
    return t == pointer && !mode.classic_procvars && e.type->kind == Kind::Proc && e.type->plain_code() && !e.bare_routine();
}

// The arithmetic type C++ computes with after promoting a value of a Pascal
// type. A subrange can use signed storage, so read it off the C++ name.
struct Native {
    u8 bytes = 0; // 0 if the type is not arithmetic
    bool uns = false, real = false;
    bool operator==(const Native&) const = default;
};
Native native(const Type* t);
Native common(Native a, Native b); // usual arithmetic conversions
// A negative i64 can also hold the high half of the QWord range. Only
// spell a promoted literal as a plain C++ int if that preserves its value.
inline bool fits_int(const Type* t, i64 value) {
    return value > INT32_MIN && value <= INT32_MAX && (value >= 0 || !t->uns);
}
namespace cpp {
extern const Type literal_int, literal_unsigned, literal_wide, literal_char, literal_bool;
}
Code number_code(const Type* t, i64 value);
Code promoted_number(const Type* t, i64 value);

// Typed values such as High(Cardinal) retain their declared width.
inline Expr ordinal_value(Type* t, i64 value, bool literal = true) {
    Expr e(t, number_code(t, value));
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
    Symbol* result_var = nullptr; // storage exists even when Result is an ordinary identifier
    Range body;
    // Separate cache inputs for the signature and the full definition.
    Range header, source;
    bool late = false; // specialized during routine body binding
    u32 binding_limit = UINT32_MAX;
    String external_name, library;
    int slot = -1;
    bool constructor = false, destructor = false, class_method = false, is_static = false;
    bool is_virtual = false, is_override = false, abstract = false, is_overload = false;
    bool external = false, forward = false, varargs = false;
    bool lifetime = false; // implicit record lifetime operator
    Convention convention = Convention::Default;
    bool nested = false, main = false, no_return = false;
    bool inline_hint = false, no_inline = false, initializer_ref = false;
    bool implementation_only = false;
    bool accessor_body = false;
    bool saved_selector = false;
    generic::Instance* instance = nullptr; // specialized routine, named by its own scope
    bool io_check = false; // a library routine that can set IOResult
    static constexpr StringView math_prefix = "ps_math_"; // paired with ps_pc_ for PC24 calls
    bool precision_math = false;
    bool class_init = false; // class constructor or destructor, run by its unit
    unsigned specialization_depth = 0;
    unsigned locals = 0;
    mutable u32 cxx_name = 0; // assigned and read by the C++ frontend only
    Vec<Routine*> children;
    Routine* parent = nullptr;
    bool anonymous = false;
    Vec<Symbol*> outer; // enclosing storage used by this routine or a child
    Vec<Symbol*> boxed; // own storage that outlives the frame through a closure
    struct Held { String type, name; };
    Vec<Held> held; // temporaries that live until the routine returns
    Vec<Routine*> boxes; // enclosing routines whose box is needed here
    Vec<Symbol*> captures; // storage referenced from this frame's methods
    bool needs_parent = false;
    bool accessor_candidate() const {
        if (!body || nested || is_virtual || constructor || destructor || no_inline ||
            initializer_ref || inline_hint || !external_name.empty() ||
            !(result->ordinal() || result->pointer() || result->real())) return false;
        for (auto& p : params)
            if (p.pass == Pass::Out || !(p.type->ordinal() || p.type->pointer() || p.type->real())) return false;
        return true;
    }
    bool saves_selector() const {
        return inline_hint && !no_inline && !owner && (result->ordinal() || result->real());
    }
    bool share_body() const {
        // An external alias needs one linkable definition even without a direct Pascal caller.
        return (inline_hint || accessor_body) && !no_inline && !lifetime && !initializer_ref &&
               !nested && !is_virtual && body && external_name.empty();
    }
    bool local_prototype() const { return implementation_only && external_name.empty() && !initializer_ref; }
};

struct Scope {
    bool members() const { return owner && owner->members == this; }
    Scope* parent = nullptr;
    Module* module = nullptr;
    Routine* routine = nullptr;
    Type* owner = nullptr;
    StringMap<Symbol*> names;
    Vec<Symbol*> vars;
    struct Import { Module* unit; String name; };
    Vec<Import> uses;
    struct Helper { Type* type; u32 declared_at; };
    Vec<Helper> helpers;
    Visibility visibility = Visibility::Public;
    Symbol* local(const String& name, u32 limit = UINT32_MAX) const;
    Symbol* type(At id, usize arity, u32 limit, bool qualified = false) const;
    Scope* unit(const String& name) const;
    Symbol* qualified(const String& name, u32 limit = UINT32_MAX) const;
    Symbol* lookup(const String& name, u32 limit = UINT32_MAX,
                   Vec<Symbol*>* candidates = nullptr, bool qualified = false, bool multi = false) const;
    Symbol* active_helper(Type* extended, const String& name, u32 limit, bool multi) const;
    Vec<Symbol*> helper_overloads(const Expr& callee, u32 limit) const;
    Symbol* helper_member(Type* helper, const String& name) const;
    Symbol* member(Type* receiver, const String& name, u32 limit = UINT32_MAX, bool multi = false) const;
    Symbol* member(Type* receiver, At id, u32 limit) const {
        return member(receiver, id->text(), limit, id->mode.multi_helpers);
    }
    bool accessible(Symbol* sym, Type* receiver, Type* accessor = nullptr) const;
    void require_access(Symbol* sym, At at, Type* accessor = nullptr, Type* receiver = nullptr) const;
    Symbol* visible_member(Type* receiver, const String& name) const;
    [[noreturn]] void unknown(At id, Type* receiver = nullptr, bool qualified = false, u32 limit = UINT32_MAX) const;
};

// A noreturn directive or an unconditional initial raise prevents normal return.
bool never_returns(const Routine* r);
inline Routine* Symbol::frame() const { return scope && !scope->members() ? scope->routine : nullptr; }
inline String Symbol::box_reference() const { return "auto& " + cpp + "=" + frame()->cpp + "_box->" + cpp + ";"; }

String display_type(const Type* t);
String guid_text(StringView text); // lowercase GUID, empty on invalid input
String guid_bytes(const String& guid);
bool owns_storage(const Symbol* v);

// Buffer tokens from the first unresolved directive. As the parser selects
// branches, move active tokens into Module::tokens.
struct Undecided {
    Vec<Token> rest;
    usize next = 0; // next unread index in rest
    usize filled = 0; // next write index in Module::tokens
    bool choosing = false; // evaluating branch conditions
    Defines symbols; // current values of conditionally defined symbols
};

struct Module : Names {
    String path, name;
    String title = "Program"; // original spelling
    Vec<Token> tokens;
    Vec<Unique<Conditional>> conditionals;
    Unique<Undecided> undecided;
    Vec<String> unit_dirs; // unit search paths from local directives
    Scope* exports = nullptr;
    Scope* impl = nullptr;
    Vec<Module*> dependencies;
    Vec<Type*> type_uses; // canonical types used without a declaration, e.g. a specialization
    Vec<Type*> class_tests;
    Range initialization, finalization;
    Vec<Routine*> class_inits;
    Vec<Symbol*> resource_strings;
    Vec<Range> routines; // each routine implementation in source order
    struct Export { Range range; const Lexeme* name; };
    Vec<Export> exported; // routine headers declared in the interface section
    At implementation = nullptr;
    bool program = false, builtin = false, loading = false, visited = false;
    usize group = 0;
    usize place = 0; // unit initialization order
};

struct StandardFile {
    const char* name;
    const char* cpp;
    int fd;
};
inline constexpr StandardFile standard_files[] = {
    {"input", "ps_input", 0}, {"output", "ps_output", 1}, {"erroutput", "ps_erroutput", 2},
    {"stdout", "ps_stdout", 1}, {"stderr", "ps_stderr", 2}
};

struct Builtins {
    Type *nothing, *untyped, *nil, *boolean, *ch, *wch, *str, *utf8, *raw, *shortstr, *wide, *ptr, *pchar, *pwide;
    Type *i8, *u8, *i16, *u16, *i32, *u32, *i64, *u64, *single, *dbl, *extended, *currency;
    Type *object, *metaclass, *vararg, *set, *text_file, *binary_file, *pending_type;
    Type *variant;
    Type *guid, *iinterface; // declared in System
    Type* objc_id;
    Type* text_type(const Type* left, const Type* right) const {
        if (left->wide_text() || right->wide_text()) return wide;
        if (left->code_page == cp_utf8 || right->code_page == cp_utf8) return utf8;
        return left->code_page == cp_none ? raw : str;
    }
    bool objc_conversion(const Type* a, const Type* b) const {
        return (a == objc_id && !b->objc_name.empty()) || (b == objc_id && !a->objc_name.empty());
    }
};

// Binding state saved across nested routine and specialization requests.
struct Context {
    Module* active_module = nullptr;
    Names* names = nullptr; // set inside a routine or specialization
    Vec<Routine*>* inline_uses = nullptr; // routine references in the generated code
    At current_body = nullptr; // start of the routine's body, null in a unit's own blocks
    unsigned method_depth = 0; // specialization nesting depth
    int temporary = 0;
};
// Restore the enclosing binding context on scope exit.
struct Scoped : Context {
    Context& c;
    explicit Scoped(Context& context) : Context(context), c(context) {}
    ~Scoped() { c = *this; }
    Scoped(const Scoped&) = delete;
};

struct Compiler : Context {
    const Options& options;
    Scanner scanner;
    Optional<bool> pc24_math; // command-line override for the caller's precision mode
    Unique<Preload> preload;
    Vec<Resource> resources;
    Vec<Library> libraries;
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
    std::deque<Symbol> symbols;
    u32 declaration_order = 0;
    UnorderedSet<String> scalar_operators; // operators declared without record or array operands
    bool frozen_order = false; // replaying a generic at its original position
    bool trial = false; // specializing an unused generic only to check it
    u32 binding_limit() const { return declaration_order; }
    std::deque<Scope> scopes;
    std::deque<Routine> routines;
    Vec<Unique<Module>> modules;
    StringMap<Module*> units;
    StringMap<String> unit_paths;
    Vec<Module*> order;
    Vec<Routine*> functions;
    bool split_units = false, import_accessors = false;
    // Class tests use the nearest numbered ancestor for late specializations.
    bool dynamic_classes = false;
    Groups* groups = nullptr;
    // Multiple objects may emit storage and class constructors for the same late specialization.
    Trees* trees = nullptr; // for routine bodies, if the frontend can build expressions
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
    At synthetic(String name, At site = nullptr);
    Scope* scope(Scope* parent, Module* m = nullptr);
    Symbol* define(Scope* s, At name, Role role, Type* type, String as = {});
    Type* type(Kind k, At at = nullptr, String cpp = {});
    generic::Instance* instantiate(Generic* generic, Vec<generic::Argument> arguments, At at);
    String type_key(const Type* t) const;
    Type* value_type(const Expr& e) const;
    Type* pointer(Type* base, bool pointer_math = false);
    Type* meta(Type* base);
    Type* integer(int bytes, bool uns);
    // Name literals by content to deduplicate them and keep unrelated names stable.
    StringMap<String> literals; // definitions by C++ name
    StringMap<u32> literal_numbers;
    StringMap<String> plain_text; // of narrow ASCII literals, by C++ name
    Code literal(StringView bytes, usize length, const String& quoted, bool wide);
    Code literal(StringView text);
    Code literal(const Vec<u16>& units);
    Expr text(const String& s);
    Expr integer_literal(At at, __int128 value, bool unsigned_bits = false);
    Type* array(Kind k, Type* base, i64 lo = 0, i64 hi = -1, At named = nullptr);
    Type* set_type(Type* base, i64 lo, i64 hi, At at);
    void open_routine(Scope* enclosing, Routine* r);
    Routine* declare(Scope* s, Routine&& signature, bool header, bool omitted_result = false);
    void setup();
    void setup_objects();
    Expr guid_value(const String& guid);
    Expr interface_value(Type* iface, At at);
    Code access_property(Type* owner, Code self, Symbol* prop, Type* as, Code value = nullptr);
    void setup_platform();
    struct TypeInfo { String declaration, definition; };
    StringMap<TypeInfo> type_infos;
    UnorderedMap<At, Vec<String>> attributes;
    String attribute_factories;
    String attribute_list(At decl, const String& symbol, const String& linkage, String& out) const;
    Optional<Expr> type_info(Type* t);
    String type_cell(Type* t);
    using UsedTypeInfos = OrderedMap<String, const TypeInfo*>;
    // Declare newly referenced type information.
    String declare_type_infos(StringView text, UsedTypeInfos& used) const;
    // Define it along with its dependencies.
    String define_type_infos(UsedTypeInfos& used) const;
    bool describes_classes() const;
    String class_info(Type* t, const String& linkage);
    void prepare_types();
    void define_specialization(Parser& p);
    void complete_forward(Generic* declaration);
    bool try_generic(Generic* declaration);
    void prepare_generics();
    void number_classes();
    // Types written so far. A whole program declares late types as they appear.
    struct WrittenTypes {
        usize next = 0;
        UnorderedSet<const Type*> done;
        UnorderedSet<StringView> late;
        UnorderedSet<String> interfaces;
    };
    String emit_types(const UnorderedSet<Type*>* selected, usize known, WrittenTypes& written);
    String emit_vtables(usize begin, usize end);
    String class_test(Type* t);
    String emit_resources();
    void emit_startup(String& out, const String& run);
    String signature(Routine* r, bool names = true);
    String prototype(Routine* r);
    // The text follows a marker for r->at. Return the position at its end.
    String emit_routine(Routine* r, Lines& lines);
    String boxes(Routine* r);
    Code closure(Routine* r, Type* t);
    String emit_late_storage(usize first = 0);
    String emit_late_class_inits();
    String emit_scope(Scope* s, bool global);
    String emit_storage();
    static String start_variable(const Symbol* v);
    static String finish_variable(const Symbol* v);
    String import_scope(Scope* s, const Mentions& used);
    Module* load(const String& path, StringView builtin = {});
    void load_variants(Module* m);
    bool uses_variants() const;
    void implementation(Module* m);
    void visit(Module* m);
    bool follows(const Routine* r) const; // whether the current code comes after that body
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

// Report argument-independent errors even during trial specialization.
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

// Accumulate constant text in the left operand's buffer. Only the complete
// result needs a C++ literal definition.
struct LiteralRun {
    Expr& left;
    Type* type = nullptr;
    bool append(Parser& p, const Expr& right, Type* target = nullptr);
    void finish(Parser& p);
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
            // Record the write after reads in the RHS or call arguments.
            use.mode = Access::Unevaluated;
            uses_in_statement->push_back({use.symbol, use.at, mode});
        } else use.mode = mode;
    }
    void intrinsic_access(const String& name, const Vec<Expr>& args);
    struct PreparedCall { Steps steps; Code value; Demand demand; };
    Vec<PreparedCall> prepared_calls;
    // Apply the wrapper to both the direct and prepared values. The enclosing
    // expression emits only one path.
    template<class Lower> Expr prepared_unary(Expr operand, Lower lower) {
        u32 id = operand.prepared_call;
        operand.prepared_call = 0;
        Expr alternate = operand;
        alternate.code = prepared_calls[id - 1].value;
        alternate.demand = prepared_calls[id - 1].demand;
        alternate.demand.selector = operand.demand.selector = false;
        Expr prepared = lower(std::move(alternate));
        Expr normal = lower(std::move(operand));
        prepared_calls[id - 1].value = prepared.code;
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
    String fresh_name(StringView prefix = "p") { return String(prefix) + std::to_string(++c.temporary); }
    Code fresh(StringView prefix = "p") { return cpp::name(fresh_name(prefix)); }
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
    Expr primary(Type* expected = nullptr, Designator context = Designator::Value);
    Expr anonymous(At keyword);
    Expr postfix(Expr e, Type* expected = nullptr, Designator context = Designator::Value);
    Expr lookup(At name, Designator context = Designator::Value);
    Expr generic_member(const Expr* base, Symbol* found, At name);
    Symbol* find_generic(At name, Type* receiver = nullptr) const;
    Expr field(Expr base, At name, bool type_query = false);
    Expr call(Expr callee, Vec<Expr> args);
    Optional<Expr> operator_call(At at, StringView operation, Vec<Expr> args, Type* target = nullptr);
    Code operand(const Expr& e, u32 flags = 0, const char* name = "p") const { return operand(e, e.code, flags, name); }
    Code operand(const Expr& e, Code value, u32 flags, const char* name = "p") const;
    Code nonnull(Code ptr) const { return c.options.check_nil ? cpp::check_pointer(ptr) : ptr; }
    Code pointer_query(cpp::Fragment name, InitList<cpp::Piece> args) const {
        return c.options.check_nil ? cpp::checked(name, args) : cpp::compute(name, args);
    }
    // Schedule an expression outside the statement tree.
    Code scheduled(Code x) { return x ? Scheduler(c.temporary, !proc).lower(x) : x; }
    Expr unary(At op, Expr value);
    Expr binary(At op, Expr left, Expr right);
    Expr concatenate(Expr left, Expr right, Type* t, bool delphi);
    Expr join_arrays(Span<Expr> args, Type* type, bool delphi);
    Expr intrinsic(const String& name, Vec<Expr> args, At at = nullptr);
    Expr convert(Expr e, Type* t, bool cast = false, At site = nullptr);
    void convert_elements(Expr& list, Type* element);
    Expr variant_argument(Expr e);
    Expr initialize(Type* t);
    Expr constant_value(Type* expected = nullptr, bool class_argument = false);
    Assignment assignment(Expr dest, Expr value, At site);
    // Keep a temporary until routine exit if a pointer can reach it or
    // its finalizer can run Pascal code.
    Code keep(Code value, const Type* t, At at);
    void keep(Expr& e, At at);
    void keep_receiver(Expr& callee, At at);
    Expr hold(Expr e);
    Lines lines;          // position at the end of the last lowered body
    String lowered(body::Statement& root);
    String statement_list();
    String routine_body();
    Code emit_call(Routine* r, Expr callee, const Vec<Code>& args);
};

// A case statement and a case expression parse identical label lists.
struct CaseLabels {
    Parser& p;
    Expr selector;
    Code value; // name of the captured selector
    OrderedMap<u64, u64> ordinals;
    OrderedMap<String, String> strings;
    explicit CaseLabels(Parser& parser);
    Vec<Expr> patterns(bool* matches = nullptr);
    static Code capture(Code name, const Expr& selector);
    static Code test(Code name, const Vec<Expr>& patterns);
    bool finished() const;
    bool exhaustive() const;
};

Type* signature_type(Parser& p);
Convention routine_convention(Parser& p);
i64 type_bytes(Type* t);
namespace objects { bool own_lifetime(const Type* t); } // declares lifetime operators
i64 delphi_stride(Type* t);
bool renamed(const Type* a, const Type* b);
bool same_parameter_types(const Vec<Param>& a, const Vec<Param>& b);
bool matching(const Vec<Param>& a, const Vec<Param>& b);

// Binding rules for built-ins without formal parameters. Bits 0 through 6 map to
// individual arguments. Bit 7 covers all remaining arguments.
struct BuiltinFacts {
    bool takes_type = false; // accepts a type in place of a value
    bool type_only = false;  // does not evaluate its argument
    bool extent = false;     // skip evaluation for fixed-length types
    bool unary = false;      // applies to a scheduled call's result
    enum : u8 { Keep, Text, Real } variant = Keep; // Variant argument conversion
    u8 writes = 0, updates = 0;
    u8 addresses = 0; // address may be used to initialize storage
    static bool has(u8 mask, usize i) { return mask >> min(i, usize{7}) & 1; }
};
const BuiltinFacts* builtin_facts(StringView name);
String param_type(const Param& p);
String proc_signature(const Type* t);
String unit_id(const Module* m);
// Static link for a nested call.
String nested_frame(Routine* caller, Routine* target, At at);
String quoted(StringView s);
String wide_literal(const Vec<u16>& units);
Vec<u16> utf16_literal(StringView s);
StringView library_unit(StringView name);
StringView library_name(StringView name);
StringView runtime();
StringView variant_runtime();

} // namespace Ftl::Pascal
