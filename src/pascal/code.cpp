// MIT License, see LICENSE
#include "pascal/model.h"
#include "pascal/schedule.h"

namespace Ftl::Pascal {

static_assert(std::is_trivially_destructible_v<Node> && sizeof(Node) == 32);

// The frontend binds on one thread.
static NodeArena body_nodes, permanent_nodes;
static NodeArena* active_nodes = &body_nodes;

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

// Only constants outlive a routine. They have no operands left to schedule.
Stored::Stored(Expr e) : Expr(std::move(e)) {
    int names = 0;
    if (code) code = cpp::keep(Scheduler(names, true).lower(code));
    if (code && code->facts & Fact::Kept)
        origin ? error(*origin, "expected a constant expression") : fatal("a Pascal constant needs a temporary");
    Vec<Expr> items;
    for (const Expr& item : rest->items) items.push_back(Stored(item));
    rest = {};
    if (!items.empty()) rest.edit().items = std::move(items);
}

NodeScope::NodeScope() : start(body_nodes.mark()) {}
NodeScope::~NodeScope() { body_nodes.release(start); }

namespace cpp {

static constexpr struct { StringView text; Level level; } operators[] = {
    {"*", Level::Product}, {"/", Level::Product}, {"%", Level::Product}, {"+", Level::Sum}, {"-", Level::Sum},
    {"<<", Level::Shift}, {">>", Level::Shift}, {"<", Level::Relation}, {">", Level::Relation},
    {"<=", Level::Relation}, {">=", Level::Relation}, {"==", Level::Equal}, {"!=", Level::Equal},
    {"&", Level::BitAnd}, {"^", Level::BitXor}, {"|", Level::BitOr}, {"&&", Level::LogAnd}, {"||", Level::LogOr},
};

static Node* node(Op op, Level level, usize count = 0) {
    void* p = active_nodes->take(sizeof(Node) + count * sizeof(Code));
    return new (p) Node{op, level, 0, 0, u32(count), 0, nullptr, {nullptr}};
}
// These facts of an operand belong to the node that evaluates it.
static constexpr u8 inherited = Fact::Acts | Fact::Raises | Fact::Kept;
static void set(Node* n, usize i, Code x) {
    const_cast<Code*>(n->begin())[i] = x;
    if (x->op != Op::Slot || n->op == Op::Order || n->op == Op::Join) n->facts |= x->facts & inherited;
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
    Node* n = static_cast<Node*>(std::memcpy(active_nodes->take(bytes), x, bytes));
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
    char* p = static_cast<char*>(active_nodes->take(s.size()));
    if (!s.empty()) std::memcpy(p, s.data(), s.size());
    data = p;
}
Piece::Piece(Fragment s) : code(name(s)) {}

static Level name_level(StringView s) {
    return std::all_of(s.begin(), s.end(), name_char) ? Level::Primary : Level::Loose;
}

// Unknown text could name anything.
Code text(Fragment s, Level level) {
    Node* n = spell(node(Op::Text, level), s);
    n->facts = Fact::Stored;
    return n;
}
Code name(Fragment s) { return text(s, name_level({s.data, s.size})); }
Code name(const Symbol* s) {
    Node* n = node(Op::Name, name_level(s->cpp));
    n->symbol = s;
    n->facts = Fact::Stored;
    return n;
}
Code name(const Routine* r) {
    Node* n = node(Op::Routine, name_level(r->cpp));
    n->routine = r;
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
    return node(Op(u8(Op::Deref) + prefixes.find(op)), Level::Unary, {x});
}

Code infix(Code x, StringView op, Code y) {
    usize i = 0;
    while (operators[i].text != op) ++i;
    Node* n = node(Op::Binary, operators[i].level, {x, y});
    n->detail = u8(i);
    return n;
}

bool dereferenced(Code x) { return x->op == Op::Deref; }
bool own_record(Code x) { return x->op == Op::Deref && is((*x)[0], "ps_self"); }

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

Code receiver(Code x) {
    expose(x);
    Code place = x;
    while (place->op == Op::Slot) place = (*place)[0];
    return dereferenced(place) ? address(x) : call("ps_record_self", {x});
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
Code field(Code x, bool pointer, Fragment name) { return spell(field(x, pointer), name); }
Code field(Code x, bool pointer, const Symbol* s) {
    Node* n = field(x, pointer);
    n->symbol = s;
    return n;
}

Code index(Code x, Code at, bool pointer) {
    Node* n = node(Op::Index, Level::Primary, {x, at});
    n->detail = pointer ? Node::Pointer : 0;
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
static Code callee(Fragment name) {
    Node* n = const_cast<Node*>(text(name, Level::Primary));
    StringView s = leaf(n);
    if (s.starts_with("ps_") || (s.starts_with("PsT") && s.ends_with("_is")))
        n->detail = std::ranges::all_of(s, name_char) ? Node::Function : s.ends_with('>') ? Node::Instance : Node::Spelled;
    return n;
}

// Functions that only compute a value, sorted by name. Allocating doesn't
// count. A helper that isn't listed acts, which costs at most a temporary, so
// add one only if no type it is used with can run user code.
static constexpr StringView harmless[] = {
    "__builtin_huge_val", "getpid", "ps_abs", "ps_bit_scan", "ps_char_array", "ps_class", "ps_class_info", "ps_compare_byte",
    "ps_compare_words", "ps_const_address", "ps_copy", "ps_fmt_enum", "ps_fmt_real", "ps_frac", "ps_index", "ps_int", "ps_int_to_str", "ps_int_to_wide",
    "ps_is", "ps_keep", "ps_method", "ps_narrow", "ps_ordinal", "ps_pad", "ps_pos", "ps_record_self", "ps_repeat", "ps_round",
    "ps_sqr", "ps_string_code_page", "ps_strlen", "ps_supports", "ps_trunc", "ps_uint_to_str", "ps_uint_to_wide",
    "ps_upcase", "ps_upper_case", "ps_utf8_decode", "ps_utf8_encode", "ps_vararg", "ps_vararg_at", "ps_variant_boolean",
    "ps_variant_currency", "ps_variant_integer", "ps_variant_interface", "ps_variant_real", "ps_variant_text",
    "ps_variant_wide", "ps_wide_case", "ps_wide_upper", "ps_zeros", "pthread_self", "sizeof", "static_cast", "uint64_t",
};
// These raise if an operand is out of range and do nothing else.
static constexpr StringView raising[] = {
    "ps_as", "ps_checked_abs", "ps_checked_add", "ps_checked_at", "ps_checked_cast", "ps_checked_mul", "ps_checked_sub",
    "ps_checked_write", "ps_currency_checked", "ps_divmod", "ps_interface_code", "ps_slice",
};
// Adding to a set only builds a constant. Include acts as a statement.
static constexpr StringView quiet_methods[] = {"add", "add_range", "compare", "data", "has", "raw", "size", "write"};
static_assert(std::ranges::is_sorted(harmless) && std::ranges::is_sorted(raising) && std::ranges::is_sorted(quiet_methods));

// What a call does in addition to evaluating its operands.
static u8 effects(Code function) {
    if (function->op != Op::Text) return Fact::Acts;
    StringView name = leaf(function);
    name = name.substr(0, name.find('<'));
    // Constructors of runtime types, class tests and the C++ library.
    if (name.starts_with("Ps") || name.starts_with("std::") || name.starts_with("ps_pc_")) return 0;
    if (std::ranges::binary_search(harmless, name)) return 0;
    return std::ranges::binary_search(raising, name) ? Fact::Raises : Fact::Acts;
}

template<class Args> static Code invoke(Code function, const Args& args) {
    Node* n = apply(Op::Call, Level::Primary, function, args);
    n->facts |= effects(function);
    return n;
}
template<class Args> static Code invoke(Code object, Fragment name, const Args& args) {
    Node* n = spell(apply(Op::Method, Level::Primary, object, args), name);
    if (!std::ranges::binary_search(quiet_methods, StringView(name.data, name.size))) n->facts |= Fact::Acts;
    return n;
}
Code call(Fragment name, InitList<Piece> args) { return invoke(callee(name), args); }
Code call(Fragment name, const Vec<Code>& args) { return invoke(callee(name), args); }
Code call(Code function, const Vec<Code>& args) { return invoke(function, args); }
Code method(Code object, Fragment name, InitList<Piece> args) { return invoke(object, name, args); }
Code method(Code object, Fragment name, const Vec<Code>& args) { return invoke(object, name, args); }

template<class Args> static Code construct(const Type* type, const Args& args, u8 detail) {
    Node* n = apply(Op::Make, Level::Primary, nullptr, args);
    n->type = type;
    n->detail = detail;
    return n;
}
Code make(const Type* type, InitList<Piece> args) { return construct(type, args, 0); }
Code braces(const Type* type, InitList<Piece> args) { return construct(type, args, Node::Braces); }
Code braces(const Type* type, const Vec<Code>& args) { return construct(type, args, Node::Braces); }
Code list(const Vec<Code>& items) { return apply(Op::List, Level::Loose, nullptr, items); }
Code splice(Level level, InitList<Piece> parts) { return stored(apply(Op::Splice, level, nullptr, parts)); }
Code splice(Level level, const Vec<Code>& parts) { return stored(apply(Op::Splice, level, nullptr, parts)); }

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

Code sequence(const Steps& steps, Code value, bool lambda) {
    if (steps.empty()) return value;
    Node* n = node(Op::Sequence, Level::Primary, steps.size() + 1);
    for (usize i = 0; i < steps.size(); ++i) set(n, i, steps[i]);
    set(n, steps.size(), value);
    n->detail = lambda ? Node::Lambda : 0;
    if (value->op == Op::Address) n->facts |= value->facts & Fact::Split;
    return n;
}

Code slot(Code value, u32 flags, const char* name, const Type* copy) {
    Node* n = node(Op::Slot, Level::Primary, {value});
    n->facts |= value->facts & Fact::Stored;
    n->text = name;
    n->length = flags;
    n->type = copy;
    return n;
}

Code order(const Steps& steps, Code value, u8 flags) {
    if (steps.empty()) return value;
    Node* n = node(Op::Order, Level::Primary, steps.size() + 1);
    for (usize i = 0; i < steps.size(); ++i) set(n, i, steps[i]);
    set(n, steps.size(), value);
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

// Slots are operands of their own, so equal expressions have to use equal
// ones at the same positions.
struct Comparison {
    Vec<Pair<Code, Code>> slots;

    bool same(Code a, Code b) {
        if (a == b) return true;
        if (!a || !b) return false;
        if (!leaf(a).empty() || !leaf(b).empty()) return leaf(a) == leaf(b) && (a->op == Op::Literal) == (b->op == Op::Literal);
        if (a->op != b->op || a->detail != b->detail || a->count != b->count || a->type != b->type || a->length != b->length) return false;
        switch (a->op) {
        case Op::Slot:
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

Code keep(Code x) {
    if (!x) return x;
    struct Active {
        NodeArena* outer = exchange(active_nodes, &permanent_nodes);
        ~Active() { active_nodes = outer; }
    } active;
    Vec<Pair<Code, Code>> slots; // a copied value has to use the copied slots
    auto copy = [&](auto& copy, Code x) -> Code {
        for (const auto& [from, to] : slots) if (from == x) return to;
        Node* n = node(x->op, x->level, x->count);
        *n = *x;
        if (x->length && x->op != Op::Slot) n->text = Fragment(StringView(x->text, x->length)).data;
        for (usize i = 0; i < x->count; ++i) set(n, i, copy(copy, (*x)[i]));
        if (x->op == Op::Slot) slots.push_back({x, n});
        return n;
    };
    return copy(copy, x);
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
    if (!(x->facts & Fact::Acts)) fatal("a call of {} doesn't state its effects", r.cpp);
    if (x->count <= r.params.size()) return;
    for (usize i = 0, first = x->count - r.params.size(); i < r.params.size(); ++i) {
        Code arg = (*x)[first + i];
        while (arg->op == Op::Index || (arg->op == Op::Field && !(arg->detail & Node::Pointer))) arg = (*arg)[0];
        Kind k = r.params[i].type->kind;
        // Only the handles of counted types are read.
        bool handle = k == Kind::String || k == Kind::Dynamic || k == Kind::Interface;
        if (arg->op == Op::Name && arg->symbol->confined() && !handle && param_type(r.params[i]).ends_with('&'))
            fatal("{} gets a reference to {}, which counts as private", r.cpp, arg->symbol->cpp);
    }
}
#endif

// Followed by the name and a closing parenthesis.
static String literal_macro(Code x) { return (x->detail & Node::Wide ? "PS_WIDE_LITERAL(" : "PS_LITERAL(") + String(leaf(x)); }

struct Writer {
    String& out;
    Trees* trees;

    // Each function returns whether the frontend can build this part. Such a
    // part is already replaced by a mark unless it is a leaf or a list.
    bool at(Code x, Level least) {
        usize start = out.size();
        bool enclose = x->level < least;
        if (enclose) out += '(';
        bool direct = write(x);
        if (enclose && direct && out[start + 1] == tree_mark) out.erase(start, 1); // one operand now
        else if (enclose) out += ')';
        return direct;
    }

    // Keep "- -x", "& &x" and "/ *x" from joining into another token.
    bool after(Code x, Level least) {
        usize start = out.size();
        char before = out.back();
        bool direct = at(x, least);
        char next = out[start];
        if ((before == next && (before == '-' || before == '+' || before == '&')) || (before == '/' && next == '*'))
            out.insert(start, 1, ' ');
        return direct;
    }

    bool items(Code x, usize first) {
        bool direct = true;
        for (usize i = first; i < x->count; ++i) {
            if (i > first) out += ',';
            direct &= write((*x)[i]);
        }
        return direct;
    }

    // C++ that the frontend may read more than once, such as a lambda.
    void verbatim(Code x) { Writer{out, nullptr}.emit(x); }

    bool write(Code x) {
        if (!trees) return emit(x);
        usize start = out.size(), count = trees->list.size();
        if (!emit(x)) return false;
        switch (x->op) {
        case Op::Text: case Op::Name: case Op::Routine: case Op::Number: case Op::List: case Op::Place: case Op::Enclosed: return true;
        default: break;
        }
        out.resize(start);
        trees->list.resize(count);
        trees->list.push_back(x);
        out += tree_mark;
        out += std::to_string(trees->base + count);
        return true;
    }

    bool emit(Code x);
};

void write(String& out, Code x, Trees* trees) {
    usize first = trees ? trees->list.size() : 0;
    Writer{out, trees}.write(x);
    if (!trees) return;
    auto copy = [&](auto& copy, Code x) -> Code {
        // The frontend only reads values.
        while (x->op == Op::Place || x->op == Op::Enclosed) x = (*x)[0];
        usize bytes = sizeof(Node) + x->count * sizeof(Code);
        Node* n = static_cast<Node*>(std::memcpy(trees->nodes.take(bytes), x, bytes));
        if (x->length) n->text = static_cast<char*>(std::memcpy(trees->nodes.take(x->length), x->text, x->length));
        for (usize i = 0; i < x->count; ++i) set(n, i, copy(copy, (*x)[i]));
        if (x->op == Op::Literal) (trees->names += literal_macro(x)) += ')';
        return n;
    };
    for (usize i = first; i < trees->list.size(); ++i) trees->list[i] = copy(copy, trees->list[i]);
}

bool Writer::emit(Code x) {
    const Node& n = *x;
#ifdef FTL_CHECKED
    if (n.op == Op::Call && n[0]->op == Op::Routine) check_call(x);
#endif
    bool direct = true;
    switch (n.op) {
    case Op::Text:
        out += leaf(x);
        return trees && plain_leaf(leaf(x));
    case Op::Name: case Op::Routine:
        out += leaf(x);
        return trees && plain_leaf(leaf(x));
    case Op::Literal:
        (out += literal_macro(x)) += ')';
        return true;
    case Op::Number:
        write_number(out, n.type, n.value);
        return n.type->bytes == 8 || n.type->uns || n.value != INT32_MIN;
    case Op::Cast:
        out += '(';
        out += target(x);
        out += n.detail & Node::Pointer ? "*)" : ")";
        return at(n[0], Level::Unary);
    case Op::Deref: case Op::Address: case Op::Not: case Op::Complement: case Op::Negate:
        out += prefixes[u8(n.op) - u8(Op::Deref)];
        return after(n[0], Level::Unary);
    case Op::Binary:
        direct = at(n[0], n.level);
        out += operators[n.detail].text;
        return after(n[1], Level(u8(n.level) + 1)) & direct;
    case Op::Field:
        direct = at(n[0], Level::Primary);
        out += n.detail & Node::Pointer ? "->" : ".";
        out += n.length ? StringView(n.text, n.length) : StringView(n.symbol->cpp);
        return direct && (!n.length || plain_leaf({n.text, n.length}));
    case Op::Index:
        direct = at(n[0], Level::Primary);
        out += '[';
        direct &= write(n[1]);
        out += ']';
        return direct;
    case Op::Call:
        direct = n[0]->op == Op::Routine || (n[0]->op == Op::Text && n[0]->detail != Node::Spelled);
        at(n[0], Level::Primary);
        out += '(';
        direct &= items(x, 1);
        out += ')';
        return direct;
    case Op::Method:
        direct = at(n[0], Level::Primary);
        out += '.';
        out.append(n.text, n.length);
        out += '(';
        direct &= items(x, 1) && plain_leaf({n.text, n.length});
        out += ')';
        return direct;
    case Op::Make:
        out += n.type->cpp;
        out += n.detail & Node::Braces ? '{' : '(';
        direct = items(x, 0);
        out += n.detail & Node::Braces ? '}' : ')';
        return direct;
    case Op::List:
        out += '{';
        for (Code item : n) {
            direct &= write(item);
            out += ',';
        }
        out += '}';
        return direct;
    case Op::Place: return write(n[0]);
    case Op::Sequence: {
        bool lambda = n.detail & Node::Lambda;
        if (lambda && trees) return verbatim(x), false;
        out += lambda ? "[&](){" : "({";
        for (usize i = 0; i + 1 < n.count; ++i) write(n[i]);
        if (lambda) out += "return ";
        write(n[n.count - 1]);
        out += lambda ? ";}()" : ";})";
        return false;
    }
    case Op::Bind: {
        static constexpr StringView kinds[] = {"auto ", "auto& ", "auto&& "};
        out += kinds[n.detail];
        write(n[0]);
        out += '=';
        write(n[1]);
        out += ';';
        return false;
    }
    case Op::Run:
        // Unlike a statement expression, a block needs no result value.
        if (n[0]->op == Op::Sequence && !(n[0]->detail & Node::Lambda)) {
            out += '{';
            for (Code step : *n[0]) write(step);
            out += ";}";
            return false;
        }
        write(n[0]);
        out += ';';
        return false;
    case Op::Splice:
        if (trees && n.count && leaf(n[0]).starts_with('[')) return verbatim(x), false;
        for (Code part : n) write(part);
        return false;
    case Op::Enclosed: return at(n[0], Level(n.value));
    case Op::Order: case Op::Slot: case Op::Join: case Op::Append: case Op::Written:
        fatal("Pascal expression written before scheduling");
    }
    return false;
}

String text(Code x) {
    String out;
    write(out, x);
    return out;
}

} // namespace cpp

} // namespace Ftl::Pascal
