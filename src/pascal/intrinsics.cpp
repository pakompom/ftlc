// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

namespace intr {

// Keep binary80 precision until conversion. Rounding to binary64 first
// can change the integer part.
static Expr real_constant(Type* t, X87Bits v) {
    Expr e(t, real_code(v, t->bytes == 4));
    e.real = v;
    e.demand = {0, true, true};
    return e;
}

// Scale the radicand for a normalized 64-bit integer root. Even the
// smallest positive binary80 subnormal has a normal square root.
static X87Bits constant_sqrt(X87Bits v) {
    if (v.zero()) return v;
    int exponent = v.se - 16383;
    if (!v.se) {
        int shift = __builtin_clzll(v.m);
        v.m <<= shift;
        exponent = -16382 - shift;
    }
    u128 n = u128(v.m) << (63 + (exponent & 1));
    u64 root = 0;
    for (int bit = 63; bit >= 0; --bit) {
        u64 trial = root | (u64{1} << bit);
        if (u128(trial) * trial <= n) root = trial;
    }
    // (root + 1/2)^2 = root^2 + root + 1/4, so a tie is impossible.
    if (n - u128(root) * root > root) ++root;
    return {root, u16(16383 + (exponent >> 1))};
}

// Fold in Double by default and in binary80 for LEGACYPC24.
static Optional<Expr> fold_real(const Builtins& b, const String& name, X87Bits v, bool x87) {
    if (!x87) v = x87_from_double(x87_to_f64(v));
    if (name == "abs") {
        v.se &= 0x7fff;
        return real_constant(b.extended, v);
    }
    if (name == "sqr") {
        X87Bits squared = x87_from_double(x87_to_f64(v) * x87_to_f64(v));
        if (!x87 || x87_fold('*', v, v, &squared)) return real_constant(b.extended, squared);
        return {};
    }
    bool integer = name == "round" || name == "trunc";
    if (!integer && name != "int" && name != "frac") return {};
    if (v.top_exponent()) return {};
    int drop = 16383 + 63 - (v.se & 0x7fff);
    bool negative = (v.se & 0x8000) != 0;
    if (drop <= 0 && !integer)
        return real_constant(b.extended, name == "int" ? v : x87_from_u64(0, negative));
    if (drop < 0) return {};
    u64 mag = drop < 64 ? v.m >> drop : 0;
    if (name == "round" && drop && drop <= 64) {
        u64 half = u64{1} << (drop - 1), rem = v.m & (half * 2 - 1);
        if (rem > half || (rem == half && (mag & 1))) ++mag;
    }
    if (integer) {
        if (mag > u64(INT64_MAX) + negative) return {};
        return ordinal_value(b.i64, i64(negative ? 0 - mag : mag), false);
    }
    X87Bits whole = x87_from_u64(mag, negative);
    if (name == "int") return real_constant(b.extended, whole);
    X87Bits fraction;
    if (!x87_fold('-', v, whole, &fraction)) return {};
    return real_constant(b.extended, fraction);
}

static bool checked_width(const Type* t, const Mode& mode) {
    return mode.overflow_check && t->kind == Kind::Int && t->bytes == 8;
}

// Type inquiries can occur in declarations before prepare_types propagates field lifetimes.
static bool is_managed(Type* t) {
    if (t->kind == Kind::Array) return is_managed(t->base);
    if (t->kind == Kind::Record)
        return objects::own_lifetime(t) || (t->base && is_managed(t->base)) ||
               std::ranges::any_of(t->fields, [](Symbol* f) { return is_managed(f->type); });
    return t->kind == Kind::String || t->kind == Kind::Dynamic || t->kind == Kind::Variant || (t->kind == Kind::Interface && !t->raw_interface) ||
           (t->kind == Kind::Proc && t->reference);
}

static Code enum_names(Type* t) {
    String names = "{";
    for (auto* v : t->fields)
        names += "{" + std::to_string(v->value->value) + "," + quoted(v->at->spelling()) + "},";
    return cpp::name(names + "}");
}

// The operands are added to steps in evaluation order.
static Code format(Parser& p, const Expr& e, Steps& steps, Code& width, bool str = false) {
    Type* t = e.type;
    At at = e.origin ? e.origin : p.pos;
    if (e.is_type) error(*at, "cannot write a type, expected a value");
    Code x = e.code, precision = cpp::number(cpp::literal_int, -1);
    width = precision;
    if (e.rest->format) {
        // Evaluate calls before simple loads. Write evaluates value, width,
        // then precision. Str reverses that order.
        // Both formatting and output may read the width.
        auto save = [&](const Expr& part, Code& value, u32 flags = 0) {
            if (part.type) steps.push_back(value = p.operand(part, flags));
        };
        const auto& f = *e.rest->format;
        if (str) save(f.precision, precision);
        else save(e, x);
        save(f.width, width, SlotFlag::Repeated);
        if (str) save(e, x);
        else save(f.precision, precision);
    }
    if (t->real())
        return cpp::compute("ps_fmt_real", {x, cpp::flag(t->bytes == 4), width, precision});
    if (t->kind == Kind::Bool) return cpp::compute("PsStr", {cpp::splice(Level::Assign, {cpp::at(x, Level::Primary), "?\"TRUE\":\"FALSE\""})});
    if (t->kind == Kind::Enum)
        return cpp::compute("ps_fmt_enum", {x, width, enum_names(t)});
    if (t->kind == Kind::Int)
        return t->uns ? cpp::compute("ps_uint_to_str", {x}) : cpp::compute("ps_int_to_str", {x});
    if (str) error(*at, "Str requires a number, Boolean or enumeration");
    if (t->kind == Kind::Char || t->str())
        return t->wide ? cpp::compute("PsWide", {x}) : cpp::compute("PsStr", {x});
    if (t == p.b.variant || t->characters())
        return p.convert(Expr(t, x), t->wide_text() ? p.b.wide : p.b.str).code;
    error(*at, "cannot write value of type '" + display_type(t) + "'");
}

static Code standard_file(Compiler& c, const String& name) {
    auto* sym = c.system.local(name);
    sym->referenced = true;
    return cpp::name(sym);
}

static Code io(Parser& p, const String& name, const Vec<Expr>& args, Code ck) {
    bool write = name.starts_with("write");
    Code file;
    Steps steps;
    auto run = [&](Code action) { steps.push_back(cpp::run(action)); };
    usize i = 0;
    if (!args.empty() && args[0].type->kind == Kind::TextFile) {
        if (!args[0].writable()) error(*(args[0].origin ? args[0].origin : p.pos), "expected a text file variable");
        file = p.fresh("pf");
        steps.push_back(cpp::bind(Node::Reference, file, args[0].code));
        ++i;
    } else file = standard_file(p.c, write ? "output" : "input");
    for (; i < args.size(); ++i) {
        const Expr& e = args[i];
        Type* t = e.type;
        if (write) {
            Code width = nullptr;
            Steps operands;
            Code text = format(p, e, operands, width);
            StringView writer = t->kind == Kind::String || t->wide_text() ? "ps_write_text" : "ps_write";
            run(cpp::order(operands, cpp::call(writer, {file, text, width, ck})));
        } else {
            At at = e.origin ? e.origin : p.pos;
            if (!e.writable()) error(*at, "read requires a variable");
            Code dst = e.target();
            if (t->real() || t->kind == Kind::Int) {
                // Read at native width, then apply assignment conversions and range checks.
                Type* raw = t->real() ? p.b.dbl : t->uns ? p.b.u64 : p.b.i64;
                if (t->cpp == raw->cpp && !t->base) {
                    // Direct reads update the destination even on checked I/O errors.
                    run(cpp::call("ps_read_number", {file, dst, ck}));
                } else {
                    if (e.acts()) {
                        Code place = dst;
                        dst = p.fresh();
                        steps.push_back(cpp::bind(Node::Forward, dst, place));
                    }
                    Expr number(raw, p.fresh("pn"));
                    run(cpp::splice(Level::Loose, {raw->cpp + " ", number.code}));
                    run(cpp::call("ps_read_number", {file, number.code, ck}));
                    run(cpp::splice(Level::Assign, {dst, "=", p.convert(std::move(number), t).code}));
                }
            } else if (t->kind == Kind::Enum) {
                run(cpp::call("ps_read_enum", {file, dst, enum_names(t), ck}));
            } else if (character_array(t) && !t->base->wide) {
                run(cpp::call("ps_read_chars", {file, dst, cpp::flag(t->low == 0), ck}));
            } else if (t->str() || t->kind == Kind::Char) {
                run(cpp::call("ps_read", {file, dst, ck}));
            } else error(*at, "cannot read value of type '" + display_type(t) + "'");
        }
    }
    if (write) run(cpp::call("ps_end_write", {file, cpp::flag(name == "writeln"), ck}));
    if (name == "readln") run(cpp::call("ps_line", {file, "nullptr", ck}));
    if (steps.empty()) return cpp::text("(void)0", Level::Unary);
    Code last = (*steps.back())[0];
    steps.pop_back();
    return cpp::sequence(steps, last);
}

} // namespace intr

// Argument checking and code generation for one intrinsic call.
struct Builtin {
    Parser& p;
    Compiler& c;
    const Builtins& b;
    const At& pos;
    const String& name;
    Vec<Expr>& args;
    const At at;
    const usize n;
    const Mode& mode;
    const Code ck; // runtime I/O checking flag
    const bool pc;
    Expr none{};
    Expr& a; // the first argument, if any
    Type* t;
    const Code& x;

    Builtin(Parser& parser, const String& routine, Vec<Expr>& arguments, At where)
        : p(parser), c(p.c), b(p.b), pos(p.pos), name(routine), args(arguments), at(where), n(args.size()),
          mode(at->mode), ck(cpp::flag(mode.io_check)), pc(mode.pc24), a(n ? args[0] : none), t(a.type), x(a.code) {}

    const Token& site(usize i) const { return *(args[i].origin ? args[i].origin : at); }
    [[noreturn]] void wrong_count() const { error(*at, "wrong number of arguments for '" + name + "'"); }
    Expr convert(Expr e, Type* to) { return p.convert(std::move(e), to); }

    Code as(usize i, Type* to) { return convert(args[i], to).code; }
    Code integer(usize i) {
        if (args[i].type->kind == Kind::Proc) return as(i, b.i64);
        if (args[i].type->kind != Kind::Int) error(site(i), "'" + name + "' requires an integer");
        return args[i].code;
    }
    Code var(usize i) const {
        if (!args[i].writable() || (args[i].sym && args[i].sym->role == Role::Const && !args[i].sym->typed_const))
            error(site(i), "'" + name + "' requires a variable");
        return args[i].target();
    }
    Code address_of(usize i) const { return cpp::buffer(args[i].type, var(i)); }
    static Code address(const Expr& e) {
        if (e.lvalue) return cpp::buffer(e.type, e.code);
        if (e.literal && e.type->str()) return cpp::query(e.code, "data");
        return cpp::compute("ps_const_address", {e.code});
    }
    enum FileKind { Text, Binary, Any };
    Code file(FileKind kind) const {
        if (kind == Text && t->kind != Kind::TextFile) error(site(0), "'" + name + "' requires a text file variable");
        if (kind == Binary && t->kind != Kind::BinaryFile) error(site(0), "'" + name + "' requires a binary file variable");
        if (!t->file()) error(site(0), "'" + name + "' requires a file variable");
        return var(0);
    }
    void numeric() const {
        if (a.is_type || !(t->real() || t->kind == Kind::Int))
            error(*(a.origin ? a.origin : pos), "expected a numeric value for '" + name + "'");
    }
    Type* text_type() const {
        Type* result = t;
        for (const Expr& e : args) result = b.text_type(result, e.type);
        return result;
    }

    Expr result(Type* type, Code code) const {
        Expr e(type, cpp::acting(code));
        e.invoked = true;
        e.demand = {0x1c03};
        return e;
    }
    Expr action(Code code) const { return result(b.nothing, code); }
    Expr assign(Code place, Code value) const { return action(cpp::splice(Level::Assign, {place, "=", value})); }
    Expr pure(Type* type, Code code, u16 math_cost = 0) const {
        Expr e(type, code);
        e.demand = {math_cost, type->real()};
        e.demand.calllike = math_cost != 0;
        for (const Expr& arg : args) e.demand.score |= arg.demand.score;
        return e;
    }

    Expr io(), halt(), end_of(), heap_status(), random(), str(), val(), close(), open(), text_buffer();
    Expr position(), seek(), transfer(), assertion(), assigned(), size_of(), bit_size_of(), type_info();
    Expr default_value(), bounds(), slice(), bit_scan(), arithmetic_shift(), step_variable(), odd();
    Expr upcase(), ordinal(), half(), byte_order(), magnitude(), nearest(), real_function();
    Expr pointer_storage(), unaligned(), lifetime(), allocate(), free_memory(), reallocate(), move(), fill_or_index();
    Expr compare_memory(), critical_section(), interlocked(), set_member(), set_length();
    Expr set_string(), unique_string(), set_code_page(), copy(), delete_range(), insert();
    Expr position_of(), concat(), repeat(), terminated(), utf8();
};

Expr Builtin::io() {
    if (!n || t->kind != Kind::BinaryFile) return action(intr::io(p, name, args, ck));
    if (!t->base) error(site(0), "Read and Write require a typed file or a text file");
    if (name.ends_with("ln")) error(site(0), "'" + name + "' requires a text file");
    if (n == 1) wrong_count();

    // Evaluate the file once. Each read can affect the next destination.
    Code source = p.fresh("pf");
    Steps steps{cpp::bind(Node::Reference, source, var(0))};
    Type* item = t->base;
    Code call = nullptr;
    for (usize i = 1; i < n; ++i) {
        if (call) steps.push_back(cpp::run(call));
        if (name == "write") {
            if (args[i].rest->format) error(site(i), "cannot format a typed file element");
            call = cpp::call("ps_write_record<" + item->cpp + ">", {source, as(i, item), ck});
        } else {
            Type* to = args[i].type;
            if (!same_storage(item, to) && !renamed(item, to) &&
                !(item->kind == Kind::Int && to->kind == Kind::Int && item->bytes == to->bytes))
                error(site(i), "Read requires a variable of type '" + display_type(item) + "'");
            call = cpp::call("ps_read_record", {source, var(i), ck});
        }
    }
    return action(cpp::sequence(steps, call));
}

Expr Builtin::halt() {
    return action(cpp::call("ps_halt", {n ? as(0, b.i32) : cpp::name("ps_exitcode")}));
}

Expr Builtin::end_of() {
    Vec<Code> list{n ? file(name == "eof" ? Any : Text) : intr::standard_file(c, "input"), cpp::flag(name.ends_with("eoln")), ck};
    if (name.starts_with("seek")) list.push_back(cpp::flag(true));
    return result(b.boolean, cpp::call("ps_eof", list));
}

Expr Builtin::heap_status() {
    Symbol* status = c.system.local("tfpcheapstatus");
    if (!status) p.fail("TFPCHeapStatus is unavailable");
    return result(status->type, cpp::call("ps_heap_status<" + status->type->cpp + ">"));
}

Expr Builtin::random() {
    if (n && args[0].type->kind == Kind::Int && args[0].type->bytes == 8)
        return result(b.i64, cpp::cast("int64_t", cpp::call("ps_random", {cpp::cast("int32_t", args[0].code)})));
    return n ? result(b.i32, cpp::call("ps_random", {integer(0)})) : result(b.extended, cpp::call("ps_random"));
}

Expr Builtin::str() {
    bool is_str = name == "str";
    usize dest = is_str ? 1 : 0;
    Type* out = args[dest].type;
    if (!out->str()) error(site(dest), is_str ? "Str requires a string destination" : "WriteStr requires a string destination");
    Code dst = var(dest), text = nullptr;
    for (usize i = 0; i < n; ++i) {
        if (i == dest) continue;
        const Expr& e = args[i];
        Steps operands;
        Code width;
        Code part = intr::format(p, e, operands, width, is_str);
        if (e.rest->format) part = cpp::compute("ps_pad", {part, width});
        if (e.type->wide_text() != out->wide)
            part = out->wide ? cpp::compute("PsWide", {part}) : cpp::compute("PsStr", {part});
        part = cpp::order(operands, part);
        // Emit fields from left to right, then assign once. A field can read the destination.
        text = text ? cpp::join(cpp::slot(text), cpp::slot(part), out->wide) : part;
    }
    Steps steps;
    if (dst->op != Op::Name && (args[dest].acts() || cpp::acts(text)))
        steps.push_back(dst = p.operand(args[dest], dst, SlotFlag::Always | SlotFlag::Reference));
    Code store = out->kind == Kind::ShortString ? cpp::call("ps_store_short", {dst, cpp::make(out, {text})})
                                                : cpp::splice(Level::Assign, {dst, "=", text});
    return action(cpp::order(steps, store));
}

Expr Builtin::val() {
    Type* dst = args[1].type;
    if (n == 3 && args[2].type->kind != Kind::Int)
        error(site(2), "Val requires an integer error position");
    if (!dst->real() && dst->kind != Kind::Int && dst->kind != Kind::Enum)
        error(site(1), "Val requires a numeric or enumeration destination");
    String fn = dst->real() ? "ps_val_real" : dst->kind == Kind::Enum ? "ps_val_enum" : "ps_val_integer";
    Vec<Code> list{as(0, b.str), var(1)};
    if (dst->kind == Kind::Enum) list.push_back(intr::enum_names(dst));
    Code call = cpp::call(fn, list);
    return n == 3 ? assign(var(2), call) : action(call);
}

Expr Builtin::close() {
    if (name == "flush") return action(cpp::call("ps_flush", {file(Text), ck}));
    return action(cpp::call("ps_close", {file(Any), ck}));
}

Expr Builtin::text_buffer() {
    Code size = n == 3 ? as(2, b.i64) : cpp::number(cpp::literal_int, type_bytes(args[1].type));
    return action(cpp::call("ps_set_text_buf", {file(Text), address_of(1), size}));
}

Expr Builtin::open() {
    if (t->kind == Kind::BinaryFile && name != "append") {
        Code size = n == 2 ? as(1, b.i64) : cpp::number(cpp::literal_int, t->base ? type_bytes(t->base) : 128);
        return action(cpp::call("ps_binary_open", {var(0), size, cpp::flag(name == "rewrite"), ck}));
    }
    if (n != 1) wrong_count();
    StringView access = name == "reset" ? "ps_fm_input" : name == "rewrite" ? "ps_fm_output" : "ps_fm_append";
    return action(cpp::call("ps_open", {file(Text), cpp::name(access), ck}));
}

Expr Builtin::position() {
    return result(b.i64, cpp::call("ps_records", {file(Binary), cpp::flag(name == "filesize"), ck}));
}

Expr Builtin::seek() {
    return action(cpp::call("ps_seek", {file(Binary), as(1, b.i64), ck}));
}

Expr Builtin::transfer() {
    bool writing = name == "blockwrite";
    Code buf = writing ? address(args[1]) : address_of(1);
    Code call = cpp::call("ps_block", {file(Binary), buf, as(2, b.i64), cpp::flag(writing), cpp::flag(n == 3), ck});
    if (n == 4) {
        if (args[3].type->kind != Kind::Int) error(site(3), "'" + name + "' requires an integer result variable");
        return assign(var(3), call);
    }
    return action(call);
}

Expr Builtin::assertion() {
    if (t->kind == Kind::Proc) a = p.call(std::move(a), {});
    if (a.type->kind != Kind::Bool) error(site(0), "Assert requires a Boolean condition");
    Code msg = n == 2 ? as(1, b.str) : cpp::compute("PsStr", {"\"Assertion failed\""});
    if (!mode.assertions) return action(cpp::text("(void)0", Level::Unary));
    return action(cpp::splice(Level::Assign, {cpp::at(a.code, Level::LogOr), "?(void)0:", cpp::call("ps_assertion_failed", {msg})}));
}

Expr Builtin::assigned() {
    if (a.is_type || !(t->pointer() || t->kind == Kind::Proc || t->kind == Kind::Interface || t->kind == Kind::Dynamic))
        error(*(a.origin ? a.origin : pos), "Assigned requires a pointer, object, procedure or dynamic array");
    if (a.numeric_address) return ordinal_value(b.boolean, a.value != 0, false);
    Expr e = pure(b.boolean, cpp::infix(t->kind == Kind::Dynamic ? cpp::query(x, "raw") : x, "!=", cpp::name("nullptr")));
    e.static_value = a.is_constant();
    return e;
}

Expr Builtin::size_of() {
    if (t->kind == Kind::Void || t->kind == Kind::Untyped) return ordinal_value(b.i64, 0, false);
    if (t->kind == Kind::Open) {
        // SizeOf reports the bytes in the caller's buffer, excluding the open array descriptor.
        Code size = cpp::query(x, "size");
        i64 stride = type_bytes(t->base);
        if (stride != 1) size = cpp::infix(size, "*", promoted_number(b.i64, stride));
        return pure(b.i64, size);
    }
    if (a.literal && !a.typed_text && t->byte_string())
        return ordinal_value(b.i64, i64(a.text.size()), false);
    i64 bytes = type_bytes(t);
    if (bytes > 0 || t->kind == Kind::Record || t->kind == Kind::Array)
        return ordinal_value(b.i64, bytes, false);
    return Expr(b.i64, cpp::cast("int64_t", cpp::compute("sizeof", {t->cpp})));
}

Expr Builtin::bit_size_of() {
    if (a.packed_bits) return ordinal_value(b.i64, a.packed_bits, false);
    Expr bytes = size_of();
    if (bytes.constant) return ordinal_value(b.i64, bytes.value * 8, false);
    return Expr(b.i64, cpp::infix(bytes.code, "*", cpp::name("8")));
}

Expr Builtin::type_info() {
    auto info = c.type_info(t);
    // Allow generic code to test for missing RTTI with TypeInfo(T) = nil.
    if (!info && p.proc && p.proc->specialization_depth) return convert(Expr(b.nil, "nullptr"), b.ptr);
    if (!info) error(site(0), "no type information available");
    return std::move(*info);
}

Expr Builtin::default_value() {
    if (!a.is_type) error(site(0), "Default requires a type");
    if (t->file() || t->kind == Kind::Helper ||
        (t->kind == Kind::Record && !mode.delphi && t->contains_file()))
        error(site(0), "Default does not support '" + display_type(t) + "'");
    if (t->ordinal()) return ordinal_value(t, 0, false);
    if (t->real()) return convert(intr::real_constant(b.extended, x87_from_u64(0, false)), t);
    bool pointer = t->pointer() || (t->kind == Kind::Proc && t->plain_code());
    // Default zeroes records without invoking Initialize.
    if (t->custom_lifetime) return Expr(t, cpp::stored(cpp::compute("ps_zeros<" + t->cpp + ">")));
    Expr e(t, pointer ? cpp::cast(t, cpp::name("nullptr"), true) : cpp::braces(t));
    e.literal = e.typed_text = t->str();
    e.static_value = pointer || t->kind == Kind::Set || t->kind == Kind::Dynamic || t->kind == Kind::Interface;
    e.numeric_address = pointer || t->kind == Kind::Dynamic || t->kind == Kind::Interface;
    if (p.constant_context && t->kind == Kind::Set) e.text.assign(32, 0);
    return e;
}

Expr Builtin::bounds() {
    bool low = name == "low", length = name == "length";
    if (t == b.set && a.array_constructor) {
        // Treat a bracketed list as an open array. Count duplicate and mixed-type
        // elements without evaluating them.
        i64 size = i64(a.rest->items.size());
        return length ? ordinal_value(b.i64, size, false)
                      : ordinal_value(b.i32, low ? 0 : size - 1, false);
    }
    if (t->kind == Kind::Set && !length) {
        if (t != b.set) return ordinal_value(t->base, low ? t->low : t->high, false);
        Type* elem = a.set_element;
        if (!elem || elem->kind == Kind::Int) elem = b.u8;
        if (!elem->ordinal()) error(site(0), "invalid set element type");
        return ordinal_value(elem, low ? elem->low : elem->high, false);
    }
    if (t->kind == Kind::Array) {
        if (length) return ordinal_value(b.i64, t->high - t->low + 1, false);
        Type* index = t->index ? t->index : b.i64;
        return ordinal_value(index, low ? t->low : t->high, false);
    }
    if (t->kind == Kind::ShortString && !length) return ordinal_value(b.u8, low ? 0 : t->high, false);
    if (length && t->kind == Kind::Char) return ordinal_value(b.i64, 1, false);
    if (a.literal && t->str()) {
        i64 size = t->wide ? utf16_literal(a.text).size() : a.text.size();
        // FPC treats an untyped byte literal as a zero-based array for Low and High.
        if (!length && !a.typed_text && t->byte_string())
            return ordinal_value(b.i32, low ? 0 : size - 1, false);
        Type* index = !a.typed_text ? b.i32 : low ? b.u8 : b.i64;
        return ordinal_value(length ? (t->kind == Kind::ShortString ? b.u8 : b.i64) : index, low ? 1 : size, false);
    }
    if (t->ordinal() && !length) return ordinal_value(t, low ? t->low : t->high, false);
    if (t->str() || t->array()) {
        if (low) return t->str() ? ordinal_value(b.u8, 1, false) : ordinal_value(b.i64, 0, false);
        if (a.is_type) error(site(0), "runtime bound requires a value");
        Code size = cpp::query(x, "size");
        if (!length && t->array()) size = cpp::infix(size, "-", cpp::name("1"));
        auto e = t->kind == Kind::ShortString ? pure(b.u8, cpp::cast("uint8_t", size)) : pure(b.i64, size);
        e.demand.score |= t->array() ? 0x1c47 : 0x1c43;
        e.demand.bound = true;
        e.demand.string_length = e.demand.calllike = t->str();
        return e;
    }
    if (length && !a.is_type && t->kind == Kind::Pointer && t->base && t->base->kind == Kind::Char)
        return pure(b.i64, cpp::compute("ps_strlen", {x}));
    error(site(0), "invalid argument for '" + name + "'");
}

Expr Builtin::slice() {
    if (!t->array()) error(site(0), "Slice requires an array and an element count");
    if (t->packed) error(site(0), "cannot make an open array from a bitpacked array");
    Type* view = c.array(Kind::Open, t->base);
    if (args[1].type->kind == Kind::Proc) args[1] = convert(std::move(args[1]), b.i64);
    Expr slice = pure(view, cpp::checked("ps_slice", {cpp::make(view, {x}), integer(1), cpp::flag(mode.range_check)}));
    slice.writable_view = a.writable() || a.writable_view;
    slice.slice = true;
    slice.origin = at;
    slice.rest.edit().items = std::move(args);
    return slice;
}

Expr Builtin::bit_scan() {
    if (a.is_type || t->kind != Kind::Int) error(*(a.origin ? a.origin : pos), "bit scan requires an integer");
    Type* input = name.ends_with("byte") ? b.u8 : name.ends_with("qword") ? b.u64 :
                  name.ends_with("dword") ? b.u32 : b.u16;
    Type* output = input == b.u8 ? b.u8 : b.u32;
    bool reverse = name[2] == 'r';
    Expr value = convert(a, input);
    if (value.constant) {
        u64 bits = u64(value.value);
        int index = !bits ? 255 : reverse ? 63 - __builtin_clzll(bits) : __builtin_ctzll(bits);
        return ordinal_value(output, index, false);
    }
    return pure(output, cpp::cast(output, cpp::compute("ps_bit_scan", {value.code, cpp::flag(reverse)})));
}

Expr Builtin::arithmetic_shift() {
    Type* target = name == "sarshortint" ? b.i8 : name == "sarsmallint" ? b.i16 : name == "sarlongint" ? b.i32 : b.i64;
    int mask = 8 * target->bytes - 1;
    Expr v = convert(a, target);
    Code shift = n == 1 ? cpp::name("1") : integer(1);
    if (v.constant && (n == 1 || args[1].constant))
        return ordinal_value(target, v.value >> (n == 1 ? 1 : args[1].value & mask), false);
    if (n == 2) shift = cpp::infix(shift, "&", cpp::number(cpp::literal_int, mask));
    return pure(target, cpp::cast(target, cpp::infix(v.code, ">>", shift)));
}

Expr Builtin::step_variable() {
    Code delta = n == 2 ? integer(1) : cpp::name("1");
    if (n == 2 && args[1].constant && i32(args[1].value) == args[1].value && args[1].value >= 0) delta = cpp::number(cpp::literal_int, args[1].value);
    bool up = name == "inc";
    Code dst = var(0);
    if (t == b.ptr) dst = cpp::cast("char*&", dst);
    else if (t->kind != Kind::Pointer && !t->ordinal()) error(site(0), "expected ordinal or pointer variable");
    if (t->ordinal() && t->bytes < 8 && pos->mode.range_check) {
        Code change = cpp::compute("ps_ordinal", {delta});
        return action(cpp::call("ps_step", {dst, up ? change : cpp::prefix('-', change), std::to_string(t->low), std::to_string(t->high)}));
    }
    // Only 64-bit steps need overflow checks. Narrower types use a wider register.
    if (intr::checked_width(t, pos->mode))
        return action(cpp::call("ps_checked_step", {dst, delta, cpp::flag(!up)}));
    return action(cpp::splice(Level::Assign, {cpp::at(dst, Level::Unary), up ? cpp::name("+=") : cpp::name("-="), delta}));
}

Expr Builtin::odd() {
    if (a.is_type || t->kind != Kind::Int) error(*(a.origin ? a.origin : pos), "Odd requires an integer");
    if (a.constant) return ordinal_value(b.boolean, a.value & 1, false);
    return pure(b.boolean, cpp::infix(cpp::infix(x, "&", cpp::name("1")), "!=", cpp::name("0")));
}

Expr Builtin::upcase() {
    if (t->str()) {
        if (t->wide) return pure(b.wide, cpp::compute("ps_wide_upper", {x}));
        return pure(b.str, cpp::compute("ps_upper_case", {as(0, b.str)}));
    }
    if (t->kind != Kind::Char) error(site(0), "UpCase requires a character or string");
    return pure(t, t->wide ? cpp::compute("ps_wide_case", {x, cpp::flag(true)}) : cpp::compute("ps_upcase", {x}));
}

Expr Builtin::ordinal() {
    if (a.literal && t->str() && name != "chr") {
        a = convert(a, b.wch);
        t = b.wch;
    }
    if (a.is_type || !t->ordinal()) error(*(a.origin ? a.origin : pos), "expected an ordinal value");
    Type* to = name == "chr" ? b.ch : name == "ord" ? c.integer(t->bytes, t->uns) : t;
    int step = name == "succ" ? 1 : name == "pred" ? -1 : 0;
    if (a.constant && name == "chr") {
        if (pos->mode.range_check && u64(a.value) > UINT8_MAX)
            error(*(a.origin ? a.origin : pos), "constant outside range of 'Char'");
        return ordinal_value(b.ch, u8(a.value), false);
    }
    if (step && a.constant && t->kind == Kind::Int) {
        // Infer the result width of constant Pred and Succ calls from the new value.
        return c.integer_literal(a.origin ? a.origin : pos, t->wide_ordinal(a.value) + step);
    }
    if (step && a.constant && t->kind != Kind::Int && (step > 0 ? a.value >= t->high : a.value <= t->low))
        error(*(a.origin ? a.origin : pos), "constant outside range of '" + display_type(t) + "'");
    if (step && t->ordinal() && t->bytes < 8 && pos->mode.range_check && !a.constant)
        return pure(to, cpp::checked("ps_checked_cast<" + to->cpp + ">", {cpp::infix(cpp::compute("ps_ordinal", {a.code}), step == 1 ? "+" : "-", cpp::name("1")),
            std::to_string(t->low), std::to_string(t->high)}));
    if (a.constant) return ordinal_value(to, i64(u64(a.value) + u64(step)), false);
    if (step && intr::checked_width(t, pos->mode))
        return pure(to, cpp::checked(String(step > 0 ? "ps_checked_add<" : "ps_checked_sub<") + to->cpp + ">", {a.code, "1"}));
    Code v = t == b.ch ? cpp::cast("unsigned char", a.code) : a.code;
    if (step) v = cpp::infix(v, step == 1 ? "+" : "-", cpp::name("1"));
    else if (t->cpp == to->cpp) return pure(to, v);
    return pure(to, cpp::cast(to, v, to->kind != Kind::Bool));
}

Expr Builtin::half() {
    if (t->kind == Kind::Proc) {
        a = p.call(std::move(a), {});
        t = a.type;
    }
    if (t->kind != Kind::Int) error(site(0), "expected an integer value");
    // There is no ShortInt overload. Sign-extend it to SmallInt before splitting.
    int bits = t->bytes == 1 && !t->uns ? 8 : t->bytes * 4;
    Type* out = c.integer(max(1, bits / 8), true);
    int shift = name == "hi" ? bits : 0;
    if (a.constant) return ordinal_value(out, (u64(a.value) >> shift) & ((u64{1} << bits) - 1), false);
    Code part = x;
    if (shift) part = cpp::infix(x, ">>", cpp::number(cpp::literal_int, shift));
    else if (bits == 4) part = cpp::infix(x, "&", cpp::name("15"));
    return pure(out, cpp::cast(out, part));
}

Expr Builtin::byte_order() {
    if (t->kind != Kind::Int) error(site(0), "expected an integer value");
    // Return an rvalue even when no byte swap is needed on little-endian targets.
    if (a.constant) return a;
    return pure(t, cpp::cast(t, x));
}

Expr Builtin::magnitude() {
    numeric();
    if (a.real) if (auto folded = intr::fold_real(b, name, *a.real, pc)) return *folded;
    if (t->currency) return pure(t, cpp::compute("ps_" + name, {x}), 1);
    Type* r = t->ordinal() && t->bytes < 4 ? b.i32 : t == b.u32 && !pos->mode.integer32 ? b.i64 : t->real() && t->bytes == 8 ? b.extended : t;
    if (a.constant) {
        u64 v = u64(a.value);
        if (name == "sqr") v *= v;
        else if (!t->uns && a.value < 0) v = 0 - v;
        return ordinal_value(r, i64(v), false);
    }
    if (pc && name == "sqr" && t->real())
        return pure(r, mode.compact ? cpp::compute("ps_pc_shared_sqr", {x}) : cpp::compute("ps_pc_sqr", {x}), 1);
    Code arg = r->cpp == t->cpp ? x : cpp::cast(r, x);
    if (name == "sqr") return pure(r, cpp::compute("ps_sqr", {arg}), 1);
    Code abs = intr::checked_width(r, pos->mode) ? cpp::checked("ps_checked_abs", {arg}) : cpp::compute("ps_abs", {arg});
    return pure(r, abs, t->real() ? 1 : 0xcc0);
}

Expr Builtin::nearest() {
    numeric();
    if (a.real) if (auto folded = intr::fold_real(b, name, *a.real, pc)) return *folded;
    if (t->kind == Kind::Int) return convert(a, b.i64); // exact, unlike a Double
    return pure(b.i64, cpp::compute("ps_" + name, {x}), 0x1c03);
}

Expr Builtin::real_function() {
    numeric();
    Optional<X87Bits> input = a.real;
    if ((p.constant_context || (pc && name == "sqrt")) && a.constant) {
        bool negative = !t->uns && a.value < 0;
        input = x87_from_u64(negative ? 0 - u64(a.value) : u64(a.value), negative);
    }
    if (input) {
        if (pc && name == "sqrt" && !input->top_exponent() && (input->zero() || !(input->se & 0x8000)))
            return intr::real_constant(b.extended, intr::constant_sqrt(*input));
        if (auto folded = intr::fold_real(b, name, *input, pc)) return *folded;
        if (p.constant_context && name != "int" && name != "frac") {
            double v = x87_to_f64(*input);
            double value = name == "sin" ? std::sin(v) : name == "cos" ? std::cos(v) :
                           name == "arctan" ? std::atan(v) : name == "ln" ? std::log(v) :
                           name == "exp" ? std::exp(v) : std::sqrt(v);
            return intr::real_constant(b.extended, x87_from_double(value));
        }
    }
    if (t->currency && (name == "int" || name == "frac")) return pure(t, cpp::compute("ps_" + name, {x}), 1);
    String fn;
    if (pc && name == "sqrt")
        return pure(b.extended, mode.compact ? cpp::compute("ps_pc_shared_sqrt", {x}) : cpp::compute("ps_pc_sqrt", {x}), 1);
    if (pc && (name == "exp" || name == "frac")) fn = "ps_pc_" + name;
    else if (name == "frac") fn = "ps_frac";
    else if (name == "int") fn = "std::trunc";
    else if (name == "arctan") fn = "std::atan";
    else if (name == "ln") fn = "std::log";
    else fn = "std::" + name;
    // Saturate Exp for finite binary80 inputs that overflow Double.
    // The PC24 helper treats infinite inputs as NaN.
    if (pc && name == "exp" && a.real && !a.real->top_exponent() && std::isinf(x87_to_f64(*a.real)))
        return Expr(b.extended, a.real->se & 0x8000 ? cpp::name("0.0") : cpp::compute("__builtin_huge_val"));
    if (!pc && name == "sqrt" && t->real() && t->bytes == 4 && !a.real) return pure(b.single, cpp::compute("std::sqrt", {x}), 1);
    // The PC24 helpers return float for a value recorded as Extended, which
    // would select the float overload.
    bool wide = t->wide_real() && (!pc || a.lvalue);
    Vec<Code> list{wide ? x : cpp::cast(b.extended, x)};
    if (pc && name == "exp" && a.real) list.push_back(real_code(real_residual(*a.real, x87_to_f64(*a.real))));
    return pure(b.extended, cpp::compute(fn, list), 1);
}

Expr Builtin::unaligned() {
    if (!a.lvalue) error(site(0), "Unaligned requires a variable");
    auto access = [&](Code place) {
        return cpp::field(cpp::cast("PsUnaligned<" + t->cpp + ">*", cpp::address(place)), true, "value");
    };
    Code read = access(x);
    a.code = x->facts & Fact::Split ? cpp::place(read, access(a.target()), cpp::detaches(x)) : read;
    return std::move(a);
}

Expr Builtin::pointer_storage() {
    if (name == "dispose" && t == b.ptr) return action(cpp::call("ps_dealloc", {x}));
    if (t->kind != Kind::Pointer || !t->base || t == b.ptr) error(site(0), "typed pointer expected");
    if (n == 2 && !args[1].rest->receiver) error(site(1), "expected a constructor or destructor call");
    if (name == "new" && (a.is_type || n == 2)) {
        Code create = cpp::call("ps_new<" + t->base->cpp + ">");
        if (n == 1) return result(t, create);
        Code object = args[1].rest->receiver;
        Code init = cpp::bind(Node::Copy, object, create), start = cpp::run(args[1].code);
        if (a.is_type) return result(t, cpp::sequence({init, start}, object, true));
        return action(cpp::splice(Level::Primary, {"[&](){", init, start, var(0), "=", object, ";}()"}));
    }
    if (n == 2) {
        Code object = args[1].rest->receiver;
        return action(cpp::splice(Level::Primary, {"[&](){", cpp::bind(Node::Copy, object, x), cpp::run(args[1].code),
                                                   cpp::run(cpp::call("ps_dispose", {object})), "}()"}));
    }
    if (name == "new") return assign(var(0), cpp::call("ps_new<" + t->base->cpp + ">"));
    if (t->base->kind == Kind::Array && t->base->releases_interfaces)
        return action(cpp::call("ps_dispose_ordered", {x}));
    return action(cpp::call("ps_dispose", {x}));
}

// Initialize and Finalize apply only to managed fields in existing storage.
static void change_lifetime(Type* t, const String& x, bool start, String& out) {
    if (!t->managed) return;
    if (t->custom_lifetime) out += x + (start ? ".ps_start();" : ".ps_finish();");
    else if (t->kind == Kind::Record) {
        if (t->base) change_lifetime(t->base, x, start, out);
        for (auto* f : t->fields) change_lifetime(f->type, x + "." + f->cpp, start, out);
    } else out += start ? "::new((void*)&" + x + ")" + t->cpp + "();" : x + ".ps_clear();";
}

Expr Builtin::lifetime() {
    String body;
    var(0);
    change_lifetime(t, "ps_item", name == "initialize", body);
    return action(cpp::call("ps_each", {address_of(0), n == 2 ? integer(1) : cpp::name("1"), "[](" + t->cpp + "& ps_item){" + body + "}"}));
}

Expr Builtin::allocate() {
    Code memory = name == "getmem" ? cpp::call("ps_malloc", {integer(n - 1)}) : cpp::call("ps_calloc", {"1", integer(0)});
    if (n == 1) return result(b.ptr, memory);
    if (t->kind != Kind::Pointer) error(site(0), "GetMem requires a pointer variable");
    return assign(var(0), cpp::cast(t, memory));
}

Expr Builtin::free_memory() {
    Vec<Code> list{as(0, b.ptr)};
    if (n == 2) list.push_back(integer(1));
    return result(b.i64, cpp::call("ps_free_mem", list));
}

Expr Builtin::reallocate() {
    if (t->kind != Kind::Pointer) error(site(0), "ReAllocMem requires a pointer variable");
    return result(t, cpp::call("ps_realloc", {var(0), integer(1)}));
}

Expr Builtin::move() {
    return action(cpp::call("ps_move", {address(a), address_of(1), integer(2)}));
}

Expr Builtin::fill_or_index() {
    bool fill = name.starts_with("fill");
    Kind k = args[2].type->kind;
    Type* item = name.ends_with("qword") ? b.u64 : name.ends_with("dword") ? b.u32 :
                 name.ends_with("word") ? b.u16 : b.u8;
    if (name == "indexchar") {
        if (k != Kind::Char) error(site(2), "IndexChar requires a character");
        if (args[2].type->wide) item = b.u16;
    }
    Code value = (name == "fillchar" && (k == Kind::Bool || k == Kind::Char)) || name == "indexchar"
        ? args[2].code : as(2, item);
    if (!fill) return pure(b.i64, p.pointer_query("ps_index<" + item->cpp + ">", {address(a), integer(1), value}));
    String fn = item == b.u8 ? "ps_fill" : "ps_fill_words<" + item->cpp + ">";
    return action(cpp::call(fn, {address_of(0), integer(1), value}));
}

Expr Builtin::compare_memory() {
    String fn = name == "comparedword" ? "ps_compare_words<uint32_t>" :
                name == "compareword" ? "ps_compare_words<uint16_t>" : "ps_compare_byte";
    return pure(b.i64, p.pointer_query(fn, {address(a), address(args[1]), integer(2)}));
}

Expr Builtin::critical_section() {
    if (t != c.system.local("trtlcriticalsection")->type)
        error(site(0), "expected a TRTLCriticalSection variable");
    Code section = var(0);
    if (name == "initcriticalsection") return action(cpp::method(section, "init"));
    if (name == "donecriticalsection") return action(cpp::method(section, "done"));
    if (name == "entercriticalsection") return action(cpp::method(section, "lock->lock"));
    if (name == "leavecriticalsection") return action(cpp::method(section, "lock->unlock"));
    return result(b.i32, cpp::cast("int32_t", cpp::method(section, "lock->try_lock")));
}

Expr Builtin::interlocked() {
    bool compare = name == "interlockedcompareexchange";
    if (t->kind != Kind::Pointer && !(t->kind == Kind::Int && t->bytes == 4))
        error(site(0), "expected a 32-bit integer or pointer variable");
    if (compare)
        return result(t, cpp::call("ps_compare_exchange<" + t->cpp + ">", {var(0), as(1, t), as(2, t)}));
    String fn = name == "interlockedincrement" ? "__atomic_add_fetch" : "__atomic_sub_fetch";
    return result(t, cpp::call(fn, {cpp::address(var(0)), "1", "__ATOMIC_SEQ_CST"}));
}

Expr Builtin::set_member() {
    if (t->kind != Kind::Set) error(site(0), "set variable required");
    Code element = convert(args[1], t->base).code;
    if (t->base->kind == Kind::Char && t->base->bytes == 1) element = cpp::cast("unsigned char", element);
    if (args[1].constant) element = cpp::number(cpp::literal_int, u8(args[1].value));
    return action(name == "include" ? cpp::method(var(0), "add", {element}) : cpp::method(var(0), "remove", {element}));
}

Expr Builtin::set_length() {
    if (n > 2 && t->str()) error(*at, "invalid number of dimensions for SetLength");
    if (!t->str() && t->kind != Kind::Dynamic) error(site(0), "SetLength requires a string or dynamic array");
    Vec<Code> dims;
    Type* d = t;
    for (usize i = 1; i < n; ++i) {
        if (i > 1 && (!d || d->kind != Kind::Dynamic)) error(site(i), "too many dimensions for SetLength");
        d = d->base;
        dims.push_back(integer(i));
    }
    if (t->byte_string() && t->code_page != cp_utf8) dims.push_back(cpp::name("ps_default_codepage"));
    return action(cpp::method(var(0), "resize", dims));
}

Expr Builtin::set_string() {
    if (!t->str()) error(site(0), "SetString requires a string variable");
    Type* src = args[1].type;
    Code ptr = args[1].code;
    if (src->str() || src->kind == Kind::Char) {
        src = src->wide ? b.pwide : b.pchar;
        ptr = as(1, src);
    }
    if (src != b.ptr && src != b.nil && !args[1].untyped_address &&
        !src->characters())
        error(site(1), "SetString requires a character pointer or character array");
    if (src->kind == Kind::Array) ptr = cpp::query(args[1].code, "data");
    if (src->characters() && src->base->wide != t->wide) {
        // Count source code units before conversion, including embedded NULs.
        return action(cpp::call("ps_set_transcoded", {var(0), ptr, integer(2)}));
    }
    return action(cpp::call("ps_setstring", {var(0), ptr, integer(2)}));
}

Expr Builtin::unique_string() {
    if (t->kind != Kind::String) error(site(0), "UniqueString requires a managed string variable");
    return action(cpp::call("ps_unique", {var(0)}));
}

Expr Builtin::set_code_page() {
    if (t->kind != Kind::String || t->wide) error(site(0), "SetCodePage requires a byte string variable");
    return action(cpp::call("ps_set_code_page", {var(0), as(1, b.u16), n == 3 ? as(2, b.boolean) : cpp::flag(true)}));
}

Expr Builtin::copy() {
    Type* ret = t;
    Code source = x;
    if (character_array(t)) {
        // Fixed character buffers select the string overload. Open and dynamic arrays do not.
        ret = t->base->wide ? b.wide : t->bytes <= 255 ? b.shortstr : b.str;
        Vec<Code> list{x, cpp::flag(t->low == 0)};
        for (usize i = 1; i < n; ++i) list.push_back(integer(i));
        return pure(ret, cpp::compute("ps_copy_chars<" + ret->cpp + ">", list));
    }
    if (t->array()) {
        if (t->kind != Kind::Dynamic) ret = c.array(Kind::Dynamic, t->base);
    } else if (t->kind == Kind::ShortString) {
        ret = b.shortstr;
    } else if (!t->str()) {
        ret = t->wide_text() ? b.wide : b.str;
        source = as(0, ret);
    }
    Vec<Code> list{source, n > 1 ? integer(1) : cpp::number(cpp::literal_int, !t->array())};
    if (n > 2) list.push_back(integer(2));
    // Copying array elements can invoke Pascal operators or _AddRef.
    bool acts = t->array() && t->base->observable();
    return pure(ret, acts ? cpp::call("ps_copy", list) : cpp::compute("ps_copy", list));
}

Expr Builtin::delete_range() {
    if (!t->str() && t->kind != Kind::Dynamic) error(site(0), "Delete requires a string or dynamic array");
    return action(cpp::call("ps_delete", {var(0), integer(1), integer(2)}));
}

Expr Builtin::insert() {
    Type* dst = args[1].type;
    if (!dst->str() && dst->kind != Kind::Dynamic) error(site(1), "Insert requires a string or dynamic array");
    Type* elem = dst->kind == Kind::Dynamic ? dst->base : dst->kind == Kind::ShortString ? b.str : dst;
    return action(cpp::call("ps_insert", {as(0, elem), var(1), integer(2)}));
}

Expr Builtin::position_of() {
    Type* s = text_type();
    Vec<Code> list{as(0, s), as(1, s)};
    if (n > 2) list.push_back(integer(2));
    Expr e = pure(b.i64, cpp::compute("ps_pos", list));
    e.invoked = true; // System.Pos is valid as a statement
    return e;
}

Expr Builtin::concat() {
    for (const Expr& arg : args)
        if (arg.type->kind == Kind::Dynamic) return p.join_arrays(args, arg.type, mode.delphi_order);
    Type* s = text_type();
    if (n == 1) return pure(s, as(0, s));
    Expr sum = std::move(args[0]);
    LiteralRun run{sum};
    for (usize i = 1; i < n; ++i) {
        if (run.append(p, args[i], s)) continue;
        run.finish(p);
        sum = p.concatenate(std::move(sum), std::move(args[i]), s, mode.delphi_order);
    }
    run.finish(p);
    return sum;
}

Expr Builtin::repeat() {
    Type* ch = t->wide || (a.literal && t->str()) ? b.wch : b.ch;
    return pure(ch->wide ? b.wide : b.str, cpp::compute("ps_repeat", {as(0, ch), integer(1)}));
}

Expr Builtin::terminated() {
    bool wide = name == "widechartostring" || t->wide || (t->characters() && t->base->wide);
    // A full fixed array or ShortString need not be NUL terminated.
    Code chars = t->kind == Kind::Array || t->kind == Kind::ShortString ||
            (t->kind == Kind::Pointer && t->base->kind == Kind::Char && t->base->wide != wide)
        ? cpp::query(as(0, wide ? b.wide : b.str), "data") : as(0, wide ? b.pwide : b.pchar);
    if (name == "strlen") return pure(b.i64, cpp::compute("ps_strlen", {chars}));
    return pure(b.str, cpp::compute("PsStr", {cpp::compute("PsWide", {chars})}));
}

Expr Builtin::utf8() {
    // UTF8Encode targets UTF-8. UTF8Decode interprets input bytes as UTF-8 regardless of their tag.
    bool encode = name == "utf8encode";
    if (a.literal && t->str()) {
        Expr text = convert(a, encode ? b.raw : b.wide);
        text.typed_text = encode;
        return text;
    }
    if (encode) return pure(b.raw, cpp::compute("ps_utf8_encode", {as(0, t->wide_text() ? b.wide : b.raw)}));
    return pure(b.wide, cpp::compute("ps_utf8_decode", {as(0, b.raw)}));
}

struct BuiltinEntry {
    u8 least, most;
    Expr (*emit)(Builtin&);
    BuiltinFacts facts = {};
};
static const UnorderedMap<StringView, BuiltinEntry>& builtins() {
    constexpr u8 any = 255;
    constexpr BuiltinFacts takes_type{.takes_type = true}, type_only{.takes_type = true, .type_only = true};
    constexpr BuiltinFacts extent{.takes_type = true, .extent = true}, unary{.unary = true};
    constexpr BuiltinFacts unary_real{.unary = true, .variant = BuiltinFacts::Real};
    constexpr BuiltinFacts first{.writes = 1}, updated{.updates = 1}, filled{.addresses = 1};
#define PS_CALL(member) [](Builtin& f) { return f.member(); }
#define PS_VALUE(value) [](Builtin& f) -> Expr { return value; }
    static const UnorderedMap<StringView, BuiltinEntry> table = {
        {"read", {0, any, PS_CALL(io), {.writes = 0xff}}},
        {"readln", {0, any, PS_CALL(io), {.writes = 0xff}}},
        {"write", {0, any, PS_CALL(io)}},
        {"writeln", {0, any, PS_CALL(io)}},
        {"halt", {0, 1, PS_CALL(halt)}},
        {"eof", {0, 1, PS_CALL(end_of)}},
        {"eoln", {0, 1, PS_CALL(end_of)}},
        {"seekeof", {0, 1, PS_CALL(end_of)}},
        {"seekeoln", {0, 1, PS_CALL(end_of)}},
        {"getfpcheapstatus", {0, 0, PS_CALL(heap_status)}},
        {"random", {0, 1, PS_CALL(random)}},
        {"str", {2, 2, PS_CALL(str), {.writes = 2}}},
        {"writestr", {2, any, PS_CALL(str), first}},
        {"val", {2, 3, PS_CALL(val), {.writes = 6}}},
        {"close", {1, 1, PS_CALL(close)}},
        {"closefile", {1, 1, PS_CALL(close)}},
        {"flush", {1, 1, PS_CALL(close)}},
        {"settextbuf", {2, 3, PS_CALL(text_buffer), {.addresses = 2}}},
        {"reset", {1, 2, PS_CALL(open)}},
        {"rewrite", {1, 2, PS_CALL(open)}},
        {"append", {1, 1, PS_CALL(open)}},
        {"filepos", {1, 1, PS_CALL(position)}},
        {"filesize", {1, 1, PS_CALL(position)}},
        {"seek", {2, 2, PS_CALL(seek)}},
        {"blockread", {3, 4, PS_CALL(transfer), {.writes = 8, .addresses = 2}}},
        {"blockwrite", {3, 4, PS_CALL(transfer), {.writes = 8}}},
        {"assert", {1, 2, PS_CALL(assertion)}},
        {"assigned", {1, 1, PS_CALL(assigned)}},
        {"unaligned", {1, 1, PS_CALL(unaligned)}},
        {"sizeof", {1, 1, PS_CALL(size_of), type_only}},
        {"bitsizeof", {1, 1, PS_CALL(bit_size_of), type_only}},
        {"typeinfo", {1, 1, PS_CALL(type_info), type_only}},
        {"default", {1, 1, PS_CALL(default_value), takes_type}},
        {"length", {1, 1, PS_CALL(bounds), {.takes_type = true, .extent = true, .variant = BuiltinFacts::Text}}},
        {"low", {1, 1, PS_CALL(bounds), type_only}},
        {"high", {1, 1, PS_CALL(bounds), extent}},
        {"slice", {2, 2, PS_CALL(slice)}},
        {"bsfbyte", {1, 1, PS_CALL(bit_scan)}},
        {"bsfword", {1, 1, PS_CALL(bit_scan)}},
        {"bsfdword", {1, 1, PS_CALL(bit_scan)}},
        {"bsfqword", {1, 1, PS_CALL(bit_scan)}},
        {"bsrbyte", {1, 1, PS_CALL(bit_scan)}},
        {"bsrword", {1, 1, PS_CALL(bit_scan)}},
        {"bsrdword", {1, 1, PS_CALL(bit_scan)}},
        {"bsrqword", {1, 1, PS_CALL(bit_scan)}},
        {"sarshortint", {1, 2, PS_CALL(arithmetic_shift)}},
        {"sarsmallint", {1, 2, PS_CALL(arithmetic_shift)}},
        {"sarlongint", {1, 2, PS_CALL(arithmetic_shift)}},
        {"sarint64", {1, 2, PS_CALL(arithmetic_shift)}},
        {"inc", {1, 2, PS_CALL(step_variable), updated}},
        {"dec", {1, 2, PS_CALL(step_variable), updated}},
        {"odd", {1, 1, PS_CALL(odd), unary}},
        {"upcase", {1, 1, PS_CALL(upcase)}},
        {"ord", {1, 1, PS_CALL(ordinal), unary}},
        {"chr", {1, 1, PS_CALL(ordinal), unary}},
        {"succ", {1, 1, PS_CALL(ordinal), unary}},
        {"pred", {1, 1, PS_CALL(ordinal), unary}},
        {"lo", {1, 1, PS_CALL(half), unary}},
        {"hi", {1, 1, PS_CALL(half), unary}},
        {"ntole", {1, 1, PS_CALL(byte_order)}},
        {"leton", {1, 1, PS_CALL(byte_order)}},
        {"abs", {1, 1, PS_CALL(magnitude), unary_real}},
        {"sqr", {1, 1, PS_CALL(magnitude), unary_real}},
        {"round", {1, 1, PS_CALL(nearest), unary}},
        {"trunc", {1, 1, PS_CALL(nearest), unary}},
        {"sin", {1, 1, PS_CALL(real_function), unary_real}},
        {"cos", {1, 1, PS_CALL(real_function), unary_real}},
        {"arctan", {1, 1, PS_CALL(real_function), unary_real}},
        {"ln", {1, 1, PS_CALL(real_function), unary_real}},
        {"exp", {1, 1, PS_CALL(real_function), unary_real}},
        {"int", {1, 1, PS_CALL(real_function), unary_real}},
        {"frac", {1, 1, PS_CALL(real_function), unary_real}},
        {"sqrt", {1, 1, PS_CALL(real_function), unary_real}},
        {"initialize", {1, 2, PS_CALL(lifetime)}},
        {"finalize", {1, 2, PS_CALL(lifetime)}},
        {"finalizearray", {3, 3, PS_VALUE(f.action(cpp::call("ps_finalize_array",
            {f.as(0, f.b.ptr), f.as(1, f.b.ptr), f.integer(2)})))}},
        {"new", {1, 2, PS_CALL(pointer_storage), {.takes_type = true, .writes = 1}}},
        {"dispose", {1, 2, PS_CALL(pointer_storage)}},
        {"getmem", {1, 2, PS_CALL(allocate), first}},
        {"allocmem", {1, 1, PS_CALL(allocate)}},
        {"freemem", {1, 2, PS_CALL(free_memory)}},
        {"reallocmem", {2, 2, PS_CALL(reallocate)}},
        {"move", {3, 3, PS_CALL(move), {.addresses = 2}}},
        {"fillchar", {3, 3, PS_CALL(fill_or_index), filled}},
        {"fillbyte", {3, 3, PS_CALL(fill_or_index), filled}},
        {"fillword", {3, 3, PS_CALL(fill_or_index), filled}},
        {"filldword", {3, 3, PS_CALL(fill_or_index), filled}},
        {"fillqword", {3, 3, PS_CALL(fill_or_index), filled}},
        {"indexchar", {3, 3, PS_CALL(fill_or_index)}},
        {"indexbyte", {3, 3, PS_CALL(fill_or_index)}},
        {"indexword", {3, 3, PS_CALL(fill_or_index)}},
        {"indexdword", {3, 3, PS_CALL(fill_or_index)}},
        {"indexqword", {3, 3, PS_CALL(fill_or_index)}},
        {"comparechar", {3, 3, PS_CALL(compare_memory)}},
        {"comparebyte", {3, 3, PS_CALL(compare_memory)}},
        {"compareword", {3, 3, PS_CALL(compare_memory)}},
        {"comparedword", {3, 3, PS_CALL(compare_memory)}},
        {"initcriticalsection", {1, 1, PS_CALL(critical_section)}},
        {"donecriticalsection", {1, 1, PS_CALL(critical_section)}},
        {"entercriticalsection", {1, 1, PS_CALL(critical_section)}},
        {"leavecriticalsection", {1, 1, PS_CALL(critical_section)}},
        {"tryentercriticalsection", {1, 1, PS_CALL(critical_section)}},
        {"interlockedincrement", {1, 1, PS_CALL(interlocked), updated}},
        {"interlockeddecrement", {1, 1, PS_CALL(interlocked), updated}},
        {"interlockedcompareexchange", {3, 3, PS_CALL(interlocked), updated}},
        {"include", {2, 2, PS_CALL(set_member)}},
        {"exclude", {2, 2, PS_CALL(set_member)}},
        {"setlength", {2, any, PS_CALL(set_length)}},
        {"setstring", {3, 3, PS_CALL(set_string)}},
        {"uniquestring", {1, 1, PS_CALL(unique_string)}},
        {"setcodepage", {2, 3, PS_CALL(set_code_page)}},
        {"copy", {1, 3, PS_CALL(copy)}},
        {"delete", {3, 3, PS_CALL(delete_range)}},
        {"insert", {3, 3, PS_CALL(insert)}},
        {"pos", {2, 3, PS_CALL(position_of), {.variant = BuiltinFacts::Text}}},
        {"concat", {1, any, PS_CALL(concat)}},
        {"stringofchar", {2, 2, PS_CALL(repeat)}},
        {"strlen", {1, 1, PS_CALL(terminated)}},
        {"widechartostring", {1, 1, PS_CALL(terminated)}},
        {"utf8encode", {1, 1, PS_CALL(utf8)}},
        {"utf8decode", {1, 1, PS_CALL(utf8)}},
        {"ioresult", {0, 0, PS_VALUE(f.result(f.b.u16, cpp::call("ps_ioresult")))}},
        {"paramcount", {0, 0, PS_VALUE(Expr(f.b.i32, cpp::infix(cpp::name("ps_argc"), "-", cpp::name("1"))))}},
        {"paramstr", {1, 1, PS_VALUE(f.result(f.b.str, cpp::call("ps_param", {f.as(0, f.b.i32)})))}},
        {"getcurrentthreadid", {0, 0, PS_VALUE(Expr(f.b.u64, cpp::cast("uint64_t", cpp::cast("uintptr_t", cpp::compute("pthread_self")))))}},
        {"getprocessid", {0, 0, PS_VALUE(Expr(f.b.i32, cpp::compute("getpid")))}},
        {"hinstance", {0, 0, PS_VALUE(Expr(f.b.u64, cpp::compute("uint64_t", {"0"})))}},
        {"pi", {0, 0, PS_VALUE(intr::real_constant(f.b.extended, real_literal("3.14159265358979323846")))}},
        {"randomize", {0, 0, PS_VALUE(f.action(cpp::call("ps_randomize")))}},
        {"get_frame", {0, 0, PS_VALUE(Expr(f.b.ptr, cpp::compute("__builtin_frame_address", {"0"})))}},
        {"exceptobject", {0, 0, PS_VALUE(Expr(f.b.object, cpp::text("ps_except_active?ps_except_active->object:nullptr", Level::Assign)))}},
        {"exceptaddr", {0, 0, PS_VALUE(Expr(f.b.ptr, cpp::text("ps_except_active?ps_except_active->address:nullptr", Level::Assign)))}},
        {"exceptframes", {0, 0, PS_VALUE(Expr(f.c.pointer(f.b.ptr), cpp::cast("void**", cpp::name("nullptr"))))}},
        {"exceptframecount", {0, 0, PS_VALUE(Expr(f.b.i32, "0"))}},
        {"dumpexceptionbacktrace", {1, 1, PS_VALUE(f.action(cpp::call("ps_dump_exception", {f.file(Builtin::Text)})))}},
        {"ismanagedtype", {1, 1, PS_VALUE(ordinal_value(f.b.boolean, intr::is_managed(f.t), false)), type_only}},
        {"gettypekind", {1, 1, PS_VALUE(ordinal_value(f.c.system.local("ttypekind")->type, rtti::kind(f.t), false)), type_only}},
        {"setmultibyteconversioncodepage", {1, 1, PS_VALUE(f.assign(cpp::name("ps_default_codepage"), f.as(0, f.b.u16)))}},
        {"stringcodepage", {1, 1, PS_VALUE(f.pure(f.b.u16, cpp::compute("ps_string_code_page", {f.as(0, f.t->wide ? f.b.wide : f.b.raw)})))}},
    };
#undef PS_CALL
#undef PS_VALUE
    return table;
}

const BuiltinFacts* builtin_facts(StringView name) {
    auto it = builtins().find(name);
    return it == builtins().end() ? nullptr : &it->second.facts;
}

Expr Parser::intrinsic(const String& name, Vec<Expr> args, At at) {
    auto entry = builtins().find(name);
    if (entry == builtins().end()) fail("unknown intrinsic '" + name + "'");
    const auto& [least, most, emit, facts] = entry->second;
    if (c.uses_variants() && facts.variant != BuiltinFacts::Keep)
        for (Expr& e : args)
            if (e.type == b.variant && !e.is_type)
                e = convert(std::move(e), facts.variant == BuiltinFacts::Text ? b.str : b.extended);
    Builtin call(*this, name, args, at ? at : pos);
    // Reject type names in value arguments before emitting runtime calls.
    if (!facts.takes_type) for (usize i = 0; i < args.size(); ++i) {
        if (args[i].is_type && args[i].type->kind != Kind::Class)
            error(call.site(i), "expected a value for '" + name + "', got a type");
        if (args[i].type == b.nothing)
            error(call.site(i), "a procedure does not return a value");
    }
    if (args.empty() && least) error(*call.at, "missing argument to '" + name + "'");
    if (args.size() < least || (most != 255 && args.size() > most)) call.wrong_count();
    return emit(call);
}

} // namespace Ftl::Pascal
