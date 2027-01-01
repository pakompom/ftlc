// MIT License, see LICENSE
#pragma once

#include "support/common.h"

namespace Ftl { enum class ExprKind : u8; }

namespace Ftl::Pascal {

struct Type;
struct Symbol;
struct Routine;

// C++ operator precedence, loosest first.
enum class Level : u8 {
    Loose, Assign, LogOr, LogAnd, BitOr, BitXor, BitAnd, Equal, Relation, Shift, Sum, Product, Unary, Primary
};

enum class Op : u8 {
    // Leaves. Text holds finished C++, such as the name of a temporary.
    Text, Name, Routine, Number,
    Literal, // a string constant, by the name of its data
    Cast, Deref, Address, Not, Complement, Negate, Binary,
    Field, Index,
    Call, Method, // the first operand is the callee or the object
    Make,         // T(...) or T{...}
    List,         // {a,b,}
    // A location with different code for reading and writing.
    Place,
    // Steps followed by a value. Bind and Run only occur as steps.
    Sequence, Bind, Run,
    Splice, // operands without separators
    Enclosed, // parentheses if the operand is looser than a level

    // The scheduler resolves these operations before emission.
    Order,   // steps in evaluation order, followed by a value that uses their slots
    Slot,    // an operand, evaluated by the Order or Join that lists it
    Join,    // string concatenation of two slots
    Append,  // a variable and a Join that starts with it
    Written, // the location of its operand is modified, not read
    CheckPointer, // checked when accessing storage, omitted when taking its address
};

// How a slot behaves in its evaluation order.
struct SlotFlag {
    enum : u32 {
        Constant = 1,
        Inline = 2,     // evaluated where the value uses it, never named
        Reference = 4,  // names a location instead of copying the value
        Always = 8,     // needs a name even if nothing interferes
        Repeated = 16,  // used more than once
        Move = 32,      // a named value is moved into its use
        Assigned = 64,  // its use converts to the same type
        Copied = 128,   // needs a copy of its own if it gets no name
        Accessed = 256, // writing the result writes to this location
        Late = 512      // evaluated after the right operand of a two-part Join
    };
};

// Builders propagate effects and scheduling requirements from their operands.
struct Fact {
    enum : u8 {
        Acts = 1,   // has an effect that another operand could notice
        Stored = 2, // names storage that something else can change or release
        Split = 4,  // reading and writing this location need different code
        Raises = 8, // can raise, but has no other effect
        Kept = 16,  // needs a temporary that lasts as long as its routine
        TextOnly = 32, // contains syntax the C++ parser must read
        Pending = 64,  // still needs scheduling or a choice of read/write access
        NilCheck = 128 // contains a pointer check that @ may omit
    };
};

// Bound nodes are immutable. Place shares operands between its two forms.
// Each use of a Slot refers to one evaluation of its operand.
struct Node {
    // Location marks an Order that returns storage or a Pascal address
    // calculation. InlineElements distinguishes fixed arrays from handles.
    // Nested marks a Join that was a single operand before conversion.
    enum : u8 { Implicit = 1, Pointer = 2, Braces = 4, Lambda = 8, Location = 16, InlineElements = 32, Wide = 64, Nested = 1 };
    // How a step names a value.
    enum Binding : u8 { Copy, Reference, Forward };
    // Resolution of a call's target in the C++ frontend.
    enum Callee : u8 { Spelled, Function, Instance };

    Op op;
    Level level;
    u8 detail;  // flags above, a binary operator or a binding
    u8 facts;
    u32 count;
    u32 length; // bytes of text
    u32 slot_flags;
    const Type* type; // conversion target, number type or wrapping integer result
    union {
        const char* text;
        i64 value;
        const Symbol* symbol;
        const Routine* routine;
    };

    const Node** begin() { return reinterpret_cast<const Node**>(this + 1); }
    const Node* const* begin() const { return reinterpret_cast<const Node* const*>(this + 1); }
    const Node* const* end() const { return begin() + count; }
    const Node* operator[](usize i) const { return begin()[i]; }
};
using Code = const Node*;
using Steps = Vec<Code>;

// Binding can recurse into other routines. Each routine restores the arena
// to its entry position when it finishes.
class NodeArena {
    struct Chunk { Unique<char[]> data; usize size; };
    Vec<Chunk> chunks;
    usize chunk = 0, used = 0;

public:
    struct Mark { usize chunk, used; };
    void* take(usize bytes);
    // Direct trees omit parentheses and collect references to string literals.
    Code copy(Code x, Vec<StringView>* literals = nullptr);
    Mark mark() const { return {chunk, used}; }
    void release(Mark to);
};

// Expressions referenced by a single piece of generated C++.
struct Trees {
    NodeArena nodes;
    Vec<const Node*> list;
    u32 base = 0; // trees in earlier pieces
    Vec<StringView> literals;
};

// Releases all nodes created in this scope. Text written from them stays valid.
class NodeScope {
    NodeArena::Mark start;

public:
    NodeScope();
    ~NodeScope();
    NodeScope(const NodeScope&) = delete;
};

namespace cpp {

inline bool name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Text for a node. String literals already have static storage.
struct Fragment {
    const char* data;
    u32 size;
    template<usize N> Fragment(const char (&s)[N]) : data(s), size(N - 1) {}
    Fragment(StringView s);
    Fragment(const String& s) : Fragment(StringView(s)) {}
};

// Parenthesize raw text unless it is a simple name or number.
struct Piece {
    Code code;
    Piece(Code c) : code(c) {}
    Piece(Fragment s);
    template<usize N> Piece(const char (&s)[N]) : Piece(Fragment(s)) {}
    Piece(const String& s) : Piece(Fragment(s)) {}
    Piece(StringView s) : Piece(Fragment(s)) {}
};

Code text(Fragment s, Level level);
Code name(Fragment s);
Code name(const Symbol* s);
Code name(const Routine* r);

Code flag(bool value);
Code number(const Type& type, i64 value); // type is one that C++ literals can have
Code cast(const Type* type, Code x, bool implicit = false);
Code cast(Fragment type, Code x, bool implicit = false); // set implicit if C++ would convert the operand by itself
Code pointer_cast(const Type* target, Code x);
Code prefix(char op, Code x);
Code infix(Code x, StringView op, Code y, const Type* wrapping = nullptr);
ExprKind binary_kind(Code x);
Code deref(Code x);
Code check_pointer(Code x);
Code address(Code x);
Code address(const Type* type, Code x); // Pascal @ and untyped arguments only compute an address
Code buffer(const Type* type, Code x);  // memory operations can accept P^ when their count is zero
Code receiver(Code x); // the address of a record for its method, even if it is a const parameter
Code field(Code x, bool pointer, const Symbol* s);
Code field(Code x, bool pointer, Fragment name);
Code index(Code x, Code at, const Type* container);

// Calls can run user code by default. For runtime helpers, compute and
// query have only their operands' effects. A checked operation can also raise.
Code call(Fragment name, InitList<Piece> args = {});
Code call(Fragment name, const Vec<Code>& args);
Code call(Code callee, const Vec<Code>& args);
Code compute(Fragment name, InitList<Piece> args = {});
Code compute(Fragment name, const Vec<Code>& args);
Code checked(Fragment name, InitList<Piece> args);
Code literal(Fragment name, bool wide);
Code method(Code object, Fragment name, InitList<Piece> args = {});
Code method(Code object, Fragment name, const Vec<Code>& args);
Code query(Code object, Fragment name, InitList<Piece> args = {});
Code make(const Type* type, InitList<Piece> args = {});
Code array_from_pointer(const Type* type, Code ptr);
Code braces(const Type* type, InitList<Piece> args = {});
Code braces(const Type* type, const Vec<Code>& args);
Code list(const Vec<Code>& items);
Code splice(Level level, InitList<Piece> parts);
Code splice(Level level, const Vec<Code>& parts);
Code place(Code read, Code write, bool detaches = false);
bool detaches(Code x); // whether writing gives a string its own buffer
Code acting(Code x); // other operations that modify storage or run user code
Code stored(Code x); // the operation returns a reference
Code kept(Code x);   // stored in a slot of the routine
bool acts(Code x);   // changes state or can raise
bool changes(Code x); // changes state
// Mark storage that another operation can reach through a reference.
void expose(Code place);

Code bind(Node::Binding how, Code name, Code value);
Code run(Code action);
// Inside a function, a statement expression avoids a lambda.
Code sequence(const Steps& steps, Code value, bool lambda = false);

Code slot(Code value, u32 flags = 0, const char* name = "p", const Type* copy = nullptr);
Code order(const Steps& steps, Code value, u8 flags = 0);
Code join(Code left, Code right, bool wide, bool nested = false);
Code first_part(Code x); // leftmost operand of a concatenation
Code append(Code place, Code join); // place equals the first part

Code at(Code x, Level least);
Code written(Code x);         // the form that modifies this location
// Omit the cast when a declaration, assignment or parameter supplies the type.
Code assigned(Code x);

StringView leaf(Code x); // text of a leaf, otherwise empty
inline bool is(Code x, StringView s) { return x && leaf(x) == s; }
bool dereferenced(Code x);
bool own_record(Code x); // the record whose method this is
Code with(Code x, const Code* operands); // the same operation on other operands
bool same(Code a, Code b);
// Visit every node that is evaluated, once.
template<class Test> bool any_part(Code x, const Test& test) {
    if (test(x)) return true;
    if (x->op == Op::Place || x->op == Op::Slot) return any_part((*x)[0], test);
    for (Code part : *x) {
        if (part->op == Op::Slot && x->op != Op::Order && x->op != Op::Join) continue;
        if (any_part(part, test)) return true;
    }
    return false;
}
bool mentions(Code x, StringView name);

String text(Code x);
// Emit C++ and optionally replace supported expressions with tree references.
void write(String& out, Code x, struct Trees* trees = nullptr);
constexpr char tree_mark = '\x01'; // followed by the number of the tree

} // namespace cpp

} // namespace Ftl::Pascal
