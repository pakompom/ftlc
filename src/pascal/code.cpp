// MIT License, see LICENSE
#include "front/ast.h"
#include "pascal/model.h"

namespace Ftl::Pascal {

static_assert(std::is_trivially_destructible_v<Node> && sizeof(Node) == 32);

// The binder owns both arenas. The C++ parser reads a separate copy per piece.
static NodeArena body_nodes, permanent_nodes;

void* NodeArena::take(usize bytes) {
    constexpr usize size = 256 << 10;
    bytes = (bytes + 7) & ~usize{7};
    while (chunk == chunks.size() || used + bytes > chunks[chunk].size) {
        if (chunk < chunks.size()) ++chunk;
        used = 0;
        // A released chunk can be too small for a long text.
        if (chunk == chunks.size() || bytes > chunks[chunk].size)
            chunks.insert(chunks.begin() + chunk, {Unique<char[]>(new char[max(size, bytes)]), max(size, bytes)});
    }
    void* p = chunks[chunk].data.get() + used;
    used += bytes;
    return p;
}

void NodeArena::release(Mark to) {
#ifdef FTL_CHECKED
    for (usize i = to.chunk; i <= chunk && i < chunks.size(); ++i) {
        usize from = i == to.chunk ? to.used : 0;
        if (from < chunks[i].size) std::memset(chunks[i].data.get() + from, 0xdd, chunks[i].size - from);
    }
#endif
    chunk = to.chunk;
    used = to.used;
}

// Constants outlive the routine that declared them.
Stored::Stored(Expr e) : Expr(std::move(e)) {
    int names = 0;
    if (code && code->facts & Fact::Kept)
        origin ? error(*origin, "expected a constant expression") : fatal("temporary in a Pascal constant expression");
    if (code) code = permanent_nodes.copy(Scheduler(names, true).lower(code));
    Vec<Expr> items;
    for (const Expr& item : rest->items) items.push_back(Stored(item));
    rest = {};
    if (!items.empty()) rest.edit().items = std::move(items);
}

NodeScope::NodeScope() : start(body_nodes.mark()) {}
NodeScope::~NodeScope() { body_nodes.release(start); }

namespace cpp {

// Both output paths use this table. The writer needs the spelling and
// precedence, and the tree reader needs the corresponding C++ operation.
static constexpr struct { StringView text; Level level; ExprKind kind; } operators[] = {
    {"*", Level::Product, ExprKind::Mul}, {"/", Level::Product, ExprKind::Div}, {"%", Level::Product, ExprKind::Rem},
    {"+", Level::Sum, ExprKind::Add}, {"-", Level::Sum, ExprKind::Sub},
    {"<<", Level::Shift, ExprKind::Shl}, {">>", Level::Shift, ExprKind::Shr},
    {"<", Level::Relation, ExprKind::Lt}, {">", Level::Relation, ExprKind::Gt},
    {"<=", Level::Relation, ExprKind::Le}, {">=", Level::Relation, ExprKind::Ge},
    {"==", Level::Equal, ExprKind::Eq}, {"!=", Level::Equal, ExprKind::Ne},
    {"&", Level::BitAnd, ExprKind::BitAnd}, {"^", Level::BitXor, ExprKind::BitXor}, {"|", Level::BitOr, ExprKind::BitOr},
    {"&&", Level::LogAnd, ExprKind::LogAnd}, {"||", Level::LogOr, ExprKind::LogOr},
};

ExprKind binary_kind(Code x) { return operators[x->detail].kind; }

static Node* node(Op op, Level level, usize count = 0) {
    void* p = body_nodes.take(sizeof(Node) + count * sizeof(Code));
    u8 facts = op == Op::Place || op >= Op::Order ? Fact::Pending : 0;
    return new (p) Node{op, level, 0, facts, u32(count), 0, 0, nullptr, {nullptr}};
}
// References to a slot need substitution. Its effects belong to the Order
// or Join that evaluates it.
static void set(Node* n, usize i, Code x) {
    constexpr u8 inherited = Fact::Acts | Fact::Raises | Fact::Kept | Fact::TextOnly | Fact::Pending | Fact::NilCheck;
    n->begin()[i] = x;
    bool reference = x->op == Op::Slot && n->op != Op::Order && n->op != Op::Join;
    n->facts |= reference ? u8(Fact::Pending) : x->facts & inherited;
}

static Node* node(Op op, Level level, InitList<Code> args) {
    Node* n = node(op, level, args.size());
    usize i = 0;
    for (Code x : args) set(n, i++, x);
    return n;
}

static Code with_fact(Code x, u8 fact) {
    if ((x->facts & fact) == fact) return x;
    usize bytes = sizeof(Node) + x->count * sizeof(Code);
    Node* n = static_cast<Node*>(std::memcpy(body_nodes.take(bytes), x, bytes));
    n->facts |= fact;
    return n;
}
Code acting(Code x) { return with_fact(x, Fact::Acts); }
Code stored(Code x) { return with_fact(x, Fact::Stored); }
Code kept(Code x) { return with_fact(x, Fact::Stored | Fact::Kept); }
bool acts(Code x) { return x && x->op != Op::Slot && x->facts & (Fact::Acts | Fact::Raises); }
bool changes(Code x) { return x && x->op != Op::Slot && x->facts & Fact::Acts; }

static Node* spell(Node* n, Fragment s) {
    n->text = s.data;
    n->length = s.size;
    return n;
}

Fragment::Fragment(StringView s) : data(nullptr), size(u32(s.size())) {
    char* p = static_cast<char*>(body_nodes.take(s.size()));
    if (!s.empty()) std::memcpy(p, s.data(), s.size());
    data = p;
}
Piece::Piece(Fragment s) : code(name(s)) {}

static Level name_level(StringView s) {
    return !s.empty() && std::ranges::all_of(s, name_char) ? Level::Primary : Level::Loose;
}

static bool plain_leaf(StringView s);

Code text(Fragment s, Level level) {
    Node* n = spell(node(Op::Text, level), s);
    n->facts = Fact::Stored | (plain_leaf({s.data, s.size}) ? 0 : Fact::TextOnly);
    return n;
}
Code name(Fragment s) {
    Node* n = spell(node(Op::Text, name_level({s.data, s.size})), s);
    n->facts = Fact::Stored;
    if (n->level != Level::Primary && !plain_leaf({s.data, s.size})) n->facts |= Fact::TextOnly;
    return n;
}
Code name(const Symbol* s) {
    Node* n = node(Op::Name, name_level(s->cpp));
    n->symbol = s;
    n->facts = Fact::Stored | (n->level == Level::Primary ? 0 : Fact::TextOnly);
    return n;
}
Code name(const Routine* r) {
    Node* n = node(Op::Routine, name_level(r->cpp));
    n->routine = r;
    if (n->level != Level::Primary) n->facts |= Fact::TextOnly;
    return n;
}

StringView leaf(Code x) {
    switch (x->op) {
        case Op::Text: case Op::Literal: return {x->text, x->length};
        case Op::Name: return x->symbol->cpp;
        case Op::Routine: return x->routine->cpp;
        default: return {};
    }
}

static const Type literal_type(Kind kind, i64 bytes, bool uns, const char* spelling) {
    Type t;
    t.kind = kind, t.bytes = bytes, t.uns = uns, t.cpp = spelling;
    return t;
}
const Type literal_int = literal_type(Kind::Int, 4, false, "int"), literal_unsigned = literal_type(Kind::Int, 4, true, "unsigned"),
           literal_wide = literal_type(Kind::Int, 8, true, "unsigned long long"),
           literal_char = literal_type(Kind::Char, 1, true, "char"), literal_bool = literal_type(Kind::Bool, 1, true, "bool");

Code literal(Fragment name, bool wide) {
    Node* n = spell(node(Op::Literal, Level::Primary), name);
    n->detail = wide ? Node::Wide : 0;
    return n;
}
Code flag(bool value) { return number(literal_bool, value); }
Code number(const Type& type, i64 value) {
    bool negative = value < 0 && !type.uns;
    Node* n = node(Op::Number, negative ? Level::Unary : Level::Primary);
    n->type = &type;
    n->value = value;
    // C++ parses -2147483648 as unary minus on a positive long.
    if (negative && type.bytes == 4 && value == INT32_MIN) n->facts |= Fact::TextOnly;
    return n;
}

// An operand of a conversion is only read.
static Code read(Code x) { return x->op == Op::Place ? (*x)[0] : x; }
static StringView target(Code x) { return x->type ? StringView(x->type->cpp) : StringView(x->text, x->length); }

// Compare C++ spellings. A pointer type can be declared or formed from its target.
static bool same_target(StringView a, bool a_pointer, StringView b, bool b_pointer) {
    if (a_pointer == b_pointer) return a == b;
    if (b_pointer) swap(a, b);
    return b.ends_with('*') && b.substr(0, b.size() - 1) == a;
}

static Code convert(Node* n, Code x, bool implicit, bool pointer) {
    x = read(x);
    StringView to = target(n);
    if (x->op == Op::Cast && same_target(target(x), x->detail & Node::Pointer, to, pointer)) return x;
    if (x->op == Op::Text && x->level == Level::Unary && !pointer) {
        StringView s = leaf(x);
        if (s.starts_with('(') && s.substr(1).starts_with(to) && s.substr(1 + to.size()).starts_with(')')) return x;
    }
    set(n, 0, x);
    n->detail = u8((implicit ? Node::Implicit : 0) | (pointer ? Node::Pointer : 0));
    return n;
}
static Code convert(const Type* type, Code x, bool implicit, bool pointer) {
    Node* n = node(Op::Cast, Level::Unary, 1);
    n->type = type;
    return convert(n, x, implicit, pointer);
}
Code cast(const Type* type, Code x, bool implicit) { return convert(type, x, implicit, false); }
Code cast(Fragment type, Code x, bool implicit) {
    return convert(spell(node(Op::Cast, Level::Unary, 1), type), x, implicit, false);
}
Code pointer_cast(const Type* type, Code x) { return convert(type, x, false, true); }

static constexpr StringView prefixes = "*&!~-"; // from Op::Deref
Code prefix(char op, Code x) {
    if (op == '*') return deref(x);
    if (op == '&') return address(x);
    auto i = prefixes.find(op);
    if (i == StringView::npos) fatal("unknown Pascal prefix operator '{}'", op);
    return node(Op(u8(Op::Deref) + i), Level::Unary, {x});
}

Code infix(Code x, StringView op, Code y, const Type* wrapping) {
    for (usize i = 0; i < std::size(operators); ++i) {
        if (operators[i].text != op) continue;
        Node* n = node(Op::Binary, operators[i].level, {x, y});
        n->detail = u8(i);
        n->type = wrapping;
        return n;
    }
    fatal("unknown Pascal binary operator '{}'", op);
}

bool dereferenced(Code x) { return x->op == Op::Deref; }
bool own_record(Code x) { return x->op == Op::Deref && is((*x)[0], "ps_self"); }

Code check_pointer(Code x) {
    if (x->op == Op::Address) return x;
    Node* n = node(Op::CheckPointer, Level::Primary, {x});
    n->facts |= Fact::Raises | Fact::NilCheck;
    return n;
}

Code deref(Code x) {
    if (x->op == Op::Address) return (*x)[0];
    Node* n = node(Op::Deref, Level::Unary, {x});
    n->facts |= Fact::Stored;
    // Other operands only yield the pointer.
    if (x->op == Op::Sequence) n->facts |= x->facts & Fact::Split;
    return n;
}

void expose(Code x) {
    switch (x->op) {
    case Op::Name: x->symbol->exposed = true; break;
    case Op::Call: case Op::Method: case Op::Splice: for (Code part : *x) expose(part); break;
    case Op::Field: if (x->detail & Node::Pointer) break; [[fallthrough]];
    case Op::Cast: case Op::Index: case Op::Place: case Op::Written: case Op::Slot: case Op::Address: case Op::Deref:
        expose((*x)[0]);
        break;
    case Op::Order: case Op::Sequence: expose((*x)[x->count - 1]); break;
    default: break;
    }
}

Code address(Code x) {
    expose(x);
    if (x->op == Op::Deref) return (*x)[0];
    Node* n = node(Op::Address, Level::Unary, {x});
    n->facts |= x->facts & Fact::Split;
    return n;
}

Code buffer(const Type* type, Code x) {
    if (type->kind == Kind::Open) return query(x, "data");
    // Let the runtime check P^ once it knows the byte count. For P^.Field
    // the base must be checked before an offset can hide a nil pointer.
    if (x->op == Op::Deref && (*x)[0]->op == Op::CheckPointer) return (*(*x)[0])[0];
    return address(x);
}

Code address(const Type* type, Code x) {
    if (type->kind == Kind::Open) return query(x, "data");
    if (!(x->facts & Fact::NilCheck)) return address(x);
    expose(x);
    Node* n = node(Op::Address, Level::Unary, {x});
    n->detail = Node::Location;
    return n;
}

Code receiver(Code x) {
    expose(x);
    Code place = x;
    while (place->op == Op::Slot) place = (*place)[0];
    return dereferenced(place) ? address(x) : compute("ps_record_self", {x});
}

static Node* field(Code x, bool pointer) {
    if (!pointer && dereferenced(x)) {
        x = address(x);
        pointer = true;
    }
    Node* n = node(Op::Field, Level::Primary, {x});
    n->detail = pointer ? Node::Pointer : 0;
    n->facts |= pointer ? u8(Fact::Stored) : x->facts & Fact::Stored;
    return n;
}
Code field(Code x, bool pointer, Fragment name) {
    Node* n = spell(field(x, pointer), name);
    if (!plain_leaf({name.data, name.size})) n->facts |= Fact::TextOnly;
    return n;
}
Code field(Code x, bool pointer, const Symbol* s) {
    if (s->variant >= 0) {
        s->scope->owner->visit_arm(s->variant, [&](const String& member) {
            x = field(x, pointer, member);
            pointer = false;
        });
    }
    Node* n = field(x, pointer);
    n->symbol = s;
    return n;
}

Code index(Code x, Code at, const Type* container) {
    Node* n = node(Op::Index, Level::Primary, {x, at});
    if (container->kind == Kind::Pointer) n->detail = Node::Pointer;
    if (container->kind == Kind::Array || container->kind == Kind::ShortString) n->detail = Node::InlineElements;
    n->facts |= x->facts & Fact::Stored;
    return n;
}

template<class Args> static Node* apply(Op op, Level level, Code first, const Args& args) {
    Node* n = node(op, level, args.size() + (first != nullptr));
    usize i = 0;
    if (first) set(n, i++, first);
    for (const Piece& x : args) set(n, i++, x.code);
    return n;
}

template<class Args> static Code invoke(Fragment name, const Args& args, u8 effects) {
    Code callee = spell(node(Op::Text, Level::Primary), name);
    Node* n = apply(Op::Call, Level::Primary, callee, args);
    n->facts |= effects;
    // The bridge resolves unqualified runtime functions and class tests.
    // Other spellings include C++ casts, constructors and lambdas.
    StringView s = leaf(callee);
    if (s.starts_with("ps_") || (s.starts_with("PsT") && s.ends_with("_is"))) {
        usize open = s.find('<');
        if (std::ranges::all_of(s.substr(0, open), name_char)) {
            if (open == StringView::npos) n->detail = Node::Function;
            else if (s.ends_with('>')) n->detail = Node::Instance;
        }
    }
    if (n->detail == Node::Spelled) n->facts |= Fact::TextOnly;
    return n;
}

Code call(Fragment name, InitList<Piece> args) { return invoke(name, args, Fact::Acts); }
Code call(Fragment name, const Vec<Code>& args) { return invoke(name, args, Fact::Acts); }
Code compute(Fragment name, InitList<Piece> args) { return invoke(name, args, 0); }
Code compute(Fragment name, const Vec<Code>& args) { return invoke(name, args, 0); }
Code checked(Fragment name, InitList<Piece> args) { return invoke(name, args, Fact::Raises); }

Code call(Code function, const Vec<Code>& args) {
    Node* n = apply(Op::Call, Level::Primary, function, args);
    n->facts |= Fact::Acts;
    if (function->op != Op::Routine) n->facts |= Fact::TextOnly;
    return n;
}

template<class Args> static Code member_call(Code object, Fragment name, const Args& args, u8 effects) {
    Node* n = spell(apply(Op::Method, Level::Primary, object, args), name);
    n->facts |= effects;
    if (!std::ranges::all_of(StringView(name.data, name.size), name_char)) n->facts |= Fact::TextOnly;
    return n;
}
Code method(Code object, Fragment name, InitList<Piece> args) { return member_call(object, name, args, Fact::Acts); }
Code method(Code object, Fragment name, const Vec<Code>& args) { return member_call(object, name, args, Fact::Acts); }
Code query(Code object, Fragment name, InitList<Piece> args) { return member_call(object, name, args, 0); }

template<class Args> static Code construct(const Type* type, const Args& args, u8 detail) {
    Node* n = apply(Op::Make, Level::Primary, nullptr, args);
    n->type = type;
    n->detail = detail;
    return n;
}
Code make(const Type* type, InitList<Piece> args) { return construct(type, args, 0); }
Code array_from_pointer(const Type* type, Code ptr) { return construct(type, InitList<Piece>{ptr}, Node::Pointer); }
Code braces(const Type* type, InitList<Piece> args) { return construct(type, args, Node::Braces); }
Code braces(const Type* type, const Vec<Code>& args) { return construct(type, args, Node::Braces); }
Code list(const Vec<Code>& items) { return apply(Op::List, Level::Loose, nullptr, items); }
template<class Args> static Code splice_parts(Level level, const Args& parts) {
    Node* n = apply(Op::Splice, level, nullptr, parts);
    n->facts |= Fact::Stored | Fact::TextOnly;
    return n;
}
Code splice(Level level, InitList<Piece> parts) { return splice_parts(level, parts); }
Code splice(Level level, const Vec<Code>& parts) { return splice_parts(level, parts); }

Code place(Code read, Code write, bool detaches) {
    Node* n = node(Op::Place, read->level, {read, write});
    n->detail = detaches;
    n->facts |= Fact::Split | (read->facts & Fact::Stored);
    return n;
}

Code bind(Node::Binding how, Code name, Code value) {
    Node* n = node(Op::Bind, Level::Loose, {name, value});
    n->detail = how;
    return n;
}
Code run(Code action) { return node(Op::Run, Level::Loose, {action}); }

static Node* with_steps(Op op, const Steps& steps, Code value) {
    Node* n = node(op, Level::Primary, steps.size() + 1);
    for (usize i = 0; i < steps.size(); ++i) set(n, i, steps[i]);
    set(n, steps.size(), value);
    return n;
}

Code sequence(const Steps& steps, Code value, bool lambda) {
    if (steps.empty()) return value;
    Node* n = with_steps(Op::Sequence, steps, value);
    n->detail = lambda ? Node::Lambda : 0;
    n->facts |= Fact::TextOnly;
    if (value->op == Op::Address) n->facts |= value->facts & Fact::Split;
    return n;
}

Code slot(Code value, u32 flags, const char* name, const Type* copy) {
    Node* n = node(Op::Slot, Level::Primary, {value});
    n->facts |= value->facts & Fact::Stored;
    n->text = name;
    n->slot_flags = flags;
    n->type = copy;
    return n;
}

Code order(const Steps& steps, Code value, u8 flags) {
    if (steps.empty()) return value;
    Node* n = with_steps(Op::Order, steps, value);
    n->detail = flags;
    if (flags & Node::Location) n->facts |= value->facts & (Fact::Split | Fact::Stored);
    return n;
}

Code join(Code left, Code right, bool wide, bool nested) {
    Node* n = node(Op::Join, Level::Primary, {left, right});
    n->detail = (wide ? Node::Wide : 0) | (nested ? Node::Nested : 0);
    return n;
}

Code first_part(Code x) {
    while (x->op == Op::Join) x = (*(*x)[0])[0];
    return x;
}

Code append(Code place, Code join) { return node(Op::Append, Level::Assign, {place, join}); }

Code at(Code x, Level least) {
    Node* n = node(Op::Enclosed, Level::Primary, {x});
    n->facts |= x->facts & Fact::Stored;
    n->value = i64(least);
    return n;
}

Code written(Code x) {
    if (!(x->facts & Fact::Split) || x->op == Op::Written) return x;
    Node* n = node(Op::Written, Level::Primary, {x});
    n->facts |= Fact::Stored | (detaches(x) ? Fact::Acts : 0);
    return n;
}

bool detaches(Code x) {
    if (x->op == Op::Written) return detaches((*x)[0]);
    if (!(x->facts & Fact::Split)) return false;
    return x->op == Op::Place ? x->detail : detaches((*x)[x->count - 1]);
}

Code with(Code x, const Code* operands) {
    if (x->op == Op::Cast) {
        Node* n = node(x->op, x->level, 1);
        n->type = x->type, n->text = x->text, n->length = x->length;
        return convert(n, operands[0], x->detail & Node::Implicit, x->detail & Node::Pointer);
    }
    Node* n = node(x->op, x->level, x->count);
    *n = *x;
    n->facts &= ~(Fact::Pending | Fact::NilCheck);
    for (usize i = 0; i < x->count; ++i) set(n, i, operands[i]);
    if (x->op == Op::Field && !(x->detail & Node::Pointer) && dereferenced(operands[0])) {
        set(n, 0, address(operands[0]));
        n->detail |= Node::Pointer;
    }
    return n;
}

Code assigned(Code x) {
    x = read(x);
    if (x->op != Op::Cast || !(x->detail & Node::Implicit)) return x;
    Code value = (*x)[0];
    // A comma or an unknown shape keeps its parentheses in an argument.
    return value->level > Level::Assign ? value : at(value, Level::Unary);
}

// Match slot definitions and uses in both expressions.
struct Comparison {
    Vec<Pair<Code, Code>> slots;

    bool same(Code a, Code b) {
        if (a == b) return true;
        if (!a || !b) return false;
        if (!leaf(a).empty() || !leaf(b).empty()) return leaf(a) == leaf(b) && (a->op == Op::Literal) == (b->op == Op::Literal);
        if (a->op != b->op || a->detail != b->detail || a->count != b->count || a->type != b->type || a->length != b->length) return false;
        switch (a->op) {
        case Op::Slot:
            if (a->slot_flags != b->slot_flags) return false;
            for (const auto& [x, y] : slots) if (x == a || y == b) return x == a && y == b;
            slots.push_back({a, b});
            return same((*a)[0], (*b)[0]);
        case Op::Place: return same((*a)[0], (*b)[0]);
        case Op::Number: case Op::Enclosed: if (a->value != b->value) return false; break;
        case Op::Field: if (!a->length && a->symbol != b->symbol) return false; [[fallthrough]];
        default: if (a->length && std::memcmp(a->text, b->text, a->length)) return false;
        }
        for (usize i = 0; i < a->count; ++i) if (!same((*a)[i], (*b)[i])) return false;
        return true;
    }
};
bool same(Code a, Code b) { return Comparison{}.same(a, b); }

bool mentions(Code x, StringView name) {
    return any_part(x, [&](Code part) { return Pascal::mentions(leaf(part), name); });
}

static void write_number(String& out, const Type* t, i64 value) {
    char digits[24];
    if (t->kind == Kind::Bool) out += value ? "true" : "false";
    else if (t->kind == Kind::Char) (out += '\'') += char(value), out += '\'';
    else {
        bool wide = t->bytes == 8, small = !wide && !t->uns;
        int n = small ? std::snprintf(digits, sizeof digits, "%d", int(value))
                      : std::snprintf(digits, sizeof digits, "%llu", (unsigned long long)(wide ? u64(value) : u32(value)));
        out.append(digits, usize(n));
        if (!small) out += wide ? "ULL" : "u";
    }
}

// Whether a leaf is a plain name or number, possibly after one unary operator.
// Type names never get here.
static bool plain_leaf(StringView s) {
    if (s.size() > 1 && (s[0] == '&' || s[0] == '*' || s[0] == '-')) s.remove_prefix(1);
    if (s.empty()) return false;
    if (s[0] < '0' || s[0] > '9') return std::ranges::all_of(s, name_char);
    bool exponent = false; // which can have a sign
    for (char c : s) {
        if (!name_char(c) && c != '.' && !(exponent && (c == '-' || c == '+'))) return false;
        exponent = c == 'p' || c == 'P' || ((c == 'e' || c == 'E') && !s.starts_with("0x"));
    }
    return true;
}

#ifdef FTL_CHECKED
// The scheduler relies on calls stating their effects, and on every variable
// that a routine can reach being exposed.
static void check_call(Code x) {
    const Routine& r = *(*x)[0]->routine;
    if (!(x->facts & Fact::Acts)) fatal("missing effects for call to {}", r.cpp);
    if (x->count <= r.params.size()) return;
    for (usize i = 0, first = x->count - r.params.size(); i < r.params.size(); ++i) {
        Code arg = (*x)[first + i];
        while (arg->op == Op::Index || (arg->op == Op::Field && !(arg->detail & Node::Pointer))) arg = (*arg)[0];
        Kind k = r.params[i].type->kind;
        // Only the handles of counted types are read.
        bool handle = k == Kind::String || k == Kind::Dynamic || k == Kind::Interface;
        if (arg->op == Op::Name && arg->symbol->confined() && !handle && r.params[i].cpp_reference())
            fatal("confined variable {} passed by reference to {}", arg->symbol->cpp, r.cpp);
    }
}
#endif

} // namespace cpp

Code NodeArena::copy(Code x, Vec<StringView>* literals) {
#ifdef FTL_CHECKED
    if (x->facts & Fact::Pending) fatal("unscheduled Pascal expression");
#endif
    if (literals) {
        while (x->op == Op::Enclosed) x = (*x)[0];
#ifdef FTL_CHECKED
        if (x->op == Op::Call && (*x)[0]->op == Op::Routine) cpp::check_call(x);
#endif
    }
    const usize bytes = sizeof(Node) + x->count * sizeof(Code);
    auto* n = static_cast<Node*>(std::memcpy(take(bytes + x->length), x, bytes));
    if (x->length) {
        char* text = reinterpret_cast<char*>(n) + bytes;
        std::memcpy(text, x->text, x->length);
        n->text = text;
    }
    for (usize i = 0; i < x->count; ++i) n->begin()[i] = copy((*x)[i], literals);
    if (literals && n->op == Op::Literal) literals->push_back(cpp::leaf(n));
    return n;
}

namespace cpp {

struct Writer {
    String& out;
    Trees* trees;

    void write(Code x, Level least = Level::Loose) {
        // A tree mark is a primary expression. Leave individual names and
        // numbers in the text, and keep braces in their initializer context.
        if (trees && !(x->facts & Fact::TextOnly) && x->op >= Op::Literal && x->op <= Op::Make) {
            out += tree_mark;
            out += std::to_string(trees->base + trees->list.size());
            trees->list.push_back(trees->nodes.copy(x, &trees->literals));
            return;
        }
        bool enclose = x->level < least;
        if (enclose) out += '(';
        emit(x);
        if (enclose) out += ')';
    }

    // Keep "- -x", "& &x" and "/ *x" from joining into another token.
    void after(Code x, Level least) {
        usize start = out.size();
        char before = out.back();
        write(x, least);
        char next = out[start];
        if ((before == next && (before == '-' || before == '+' || before == '&')) || (before == '/' && next == '*'))
            out.insert(start, 1, ' ');
    }

    void items(Code x, usize first) {
        for (usize i = first; i < x->count; ++i) {
            if (i > first) out += ',';
            write((*x)[i]);
        }
    }

    void emit(Code x);
};

void write(String& out, Code x, Trees* trees) { Writer{out, trees}.write(x); }

void Writer::emit(Code x) {
    const Node& n = *x;
#ifdef FTL_CHECKED
    if (n.op == Op::Call && n[0]->op == Op::Routine) check_call(x);
#endif
    switch (n.op) {
    case Op::Text: case Op::Name: case Op::Routine:
        out += leaf(x);
        return;
    case Op::Literal:
        out += n.detail & Node::Wide ? "PS_WIDE_LITERAL(" : "PS_LITERAL(";
        out += leaf(x);
        out += ')';
        return;
    case Op::Number:
        write_number(out, n.type, n.value);
        return;
    case Op::Cast:
        out += '(';
        out += target(x);
        out += n.detail & Node::Pointer ? "*)" : ")";
        return write(n[0], Level::Unary);
    case Op::Deref: case Op::Address: case Op::Not: case Op::Complement: case Op::Negate:
        out += prefixes[u8(n.op) - u8(Op::Deref)];
        return after(n[0], Level::Unary);
    case Op::Binary:
        write(n[0], n.level);
        out += operators[n.detail].text;
        return after(n[1], Level(u8(n.level) + 1));
    case Op::Field:
        write(n[0], Level::Primary);
        out += n.detail & Node::Pointer ? "->" : ".";
        out += n.length ? StringView(n.text, n.length) : StringView(n.symbol->cpp);
        return;
    case Op::Index:
        write(n[0], Level::Primary);
        out += '[';
        write(n[1]);
        out += ']';
        return;
    case Op::Call: case Op::Method:
        write(n[0], Level::Primary);
        if (n.op == Op::Method) {
            out += '.';
            out.append(n.text, n.length);
        }
        out += '(';
        items(x, 1);
        out += ')';
        return;
    case Op::Make:
        out += n.type->cpp;
        out += n.detail & Node::Braces ? '{' : '(';
        items(x, 0);
        out += n.detail & Node::Braces ? '}' : ')';
        return;
    case Op::List:
        out += '{';
        for (Code item : n) {
            write(item);
            out += ',';
        }
        out += '}';
        return;
    case Op::Place: return write(n[0]);
    case Op::Sequence: {
        bool lambda = n.detail & Node::Lambda;
        if (lambda && trees) return Writer{out, nullptr}.emit(x);
        out += lambda ? "[&](){" : "({";
        for (usize i = 0; i + 1 < n.count; ++i) write(n[i]);
        if (lambda) out += "return ";
        write(n[n.count - 1]);
        out += lambda ? ";}()" : ";})";
        return;
    }
    case Op::Bind: {
        static constexpr StringView kinds[] = {"auto ", "auto& ", "auto&& "};
        out += kinds[n.detail];
        write(n[0]);
        out += '=';
        write(n[1]);
        out += ';';
        return;
    }
    case Op::Run:
        // Unlike a statement expression, a block needs no result value.
        if (n[0]->op == Op::Sequence && !(n[0]->detail & Node::Lambda)) {
            out += '{';
            for (Code step : *n[0]) write(step);
            out += ";}";
            return;
        }
        write(n[0]);
        out += ';';
        return;
    case Op::Splice:
        if (trees && n.count && leaf(n[0]).starts_with('[')) return Writer{out, nullptr}.emit(x);
        for (Code part : n) write(part);
        return;
    case Op::Enclosed: return write(n[0], Level(n.value));
    case Op::Order: case Op::Slot: case Op::Join: case Op::Append: case Op::Written: case Op::CheckPointer:
        fatal("Pascal expression written before scheduling");
    }
}

String text(Code x) {
    String out;
    write(out, x);
    return out;
}

} // namespace cpp

} // namespace Ftl::Pascal
