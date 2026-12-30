// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

namespace intr {

// Keep a real literal's low bits until the conversion itself. A value
// immediately below an integer can become that integer in binary64.
static Expr real_constant(Type* t, X87Bits v) {
    Expr e(t, real_code(v));
    e.real = v;
    e.demand = {0, true, true};
    return e;
}

// Pure PC24 expressions fold in binary80. Scale the radicand so that its
// integer square root is a normalized 64-bit significand. Even the square
// root of a subnormal input has a normal binary80 exponent.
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

// Constants fold in Double. LEGACYPC24 code computed them on the x87.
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
static String flag(bool b) { return b ? "true" : "false"; }

static bool file_type(Type* t) {
    return t->cpp == "PsFile" || t->cpp == "PsBinaryFile";
}

// ObjFPC checks embedded storage recursively. Delphi accepts records with
// file fields, but a file itself is never a Default operand.
static bool default_field(Type* t, UnorderedSet<Type*>& visited) {
    if (t->kind == Kind::Array) return default_field(t->base, visited);
    if (t->kind == Kind::Record && visited.insert(t).second)
        for (auto* f : t->fields)
            if (!default_field(f->type, visited)) return false;
    return !file_type(t);
}

// Whether a value counts references that a plain copy would miss.
static bool holds_references(Type* t) {
    if (t->kind == Kind::Array) return holds_references(t->base);
    if (t->kind == Kind::Record)
        return (t->base && holds_references(t->base)) ||
               std::ranges::any_of(t->fields, [](Symbol* f) { return holds_references(f->type); });
    return t->kind == Kind::String || t->kind == Kind::Dynamic || (t->kind == Kind::Interface && !t->raw_interface) ||
           (t->kind == Kind::Proc && t->reference);
}

// Ordinals in System.TTypeKind, including the Unix WideString ABI.
static int type_kind(Type* t) {
    switch (t->kind) {
        case Kind::Void: return 1; // FPC represents $void as a zero-sized tkInteger.
        case Kind::Int: return t->bytes != 8 ? 1 : t->uns ? 20 : 19;
        case Kind::Char: return t->wide ? 17 : 2;
        case Kind::Enum: return 3;
        case Kind::Float: return 4;
        case Kind::Set: return 5;
        case Kind::Proc: return t->of_object ? 6 : 23;
        case Kind::ShortString: return 7;
        case Kind::String: return t->wide ? 24 : 9;
        case Kind::Array: return 12;
        case Kind::Record: return 13;
        case Kind::Interface: return t->raw_interface ? 22 : 14;
        case Kind::Class: return 15;
        case Kind::Bool: return 18;
        case Kind::Dynamic: return 21;
        case Kind::ClassRef: return 28;
        case Kind::Pointer: return 29;
        case Kind::Opaque: return file_type(t) ? 27 : 13;
        default: return 0;
    }
}

static String type_name(Type* t) {
    if (t->kind == Kind::Void) return "$void";
    if (t->at) return t->at->spelling();
    if (t->name == "integer") return "LongInt";
    if (t->name == "cardinal") return "LongWord";
    if (t->name == "string") return "AnsiString";
    for (auto name : {"ShortInt","Byte","SmallInt","Word","Int64","QWord","Boolean","ByteBool","WordBool",
                      "LongBool","Char","WideChar","Single","Double","WideString","ShortString","Pointer",
                      "PChar","PWideChar","TRTLCriticalSection","Text","Currency","Comp"})
        if (fold(name) == t->name) return name;
    return t->name;
}

static String enum_names(Type* t) {
    String names = "{";
    for (auto* v : t->fields)
        names += "{" + std::to_string(v->value.value) + "," + quoted(v->at->spelling()) + "},";
    return names + "}";
}

static String format(Parser& p, const Expr& e, String& code, String& width, bool str = false) {
    Type* t = e.type;
    At at = e.origin ? e.origin : p.pos;
    if (e.is_type) error(*at, "cannot write a type, expected a value");
    String x = e.code, precision = "-1";
    width = "-1";
    if (e.format) {
        // Evaluate calls before simple loads. Write processes the value
        // before the qualifiers. Str passes its arguments in reverse.
        auto save = [&](const Expr& part, String& value) {
            if (part.type) value = part.effect ? p.capture(code, part, part.type, part.code) : part.code;
        };
        const auto& f = *e.format;
        if (str) save(f.precision, precision);
        else save(e, x);
        save(f.width, width);
        if (str) save(e, x);
        else save(f.precision, precision);
        // Both the formatter and the output routine can consume the width.
        if (!f.width.effect && !f.width.constant)
            width = p.capture(code, f.width, f.width.type, f.width.code);
    }
    if (t->real())
        return "ps_fmt_real(" + x + "," + flag(t->bytes == 4) + "," + width + "," + precision + ")";
    if (t->kind == Kind::Bool) return "PsStr((" + x + ")?\"TRUE\":\"FALSE\")";
    if (t->kind == Kind::Enum)
        return "ps_fmt_enum(" + x + "," + width + "," + enum_names(t) + ")";
    if (t->kind == Kind::Int)
        return String(t->uns ? "ps_uint_to_str(" : "ps_int_to_str(") + x + ")";
    if (str) error(*at, "Str requires a number, Boolean or enumeration");
    if (t->kind == Kind::Char) {
        if (t->wide) return "PsStr(PsWide((char16_t)(" + x + ")))";
        return "PsStr((char)(" + x + "))";
    }
    if (t->str()) return "PsStr(" + x + ")";
    if ((t->kind == Kind::Pointer || t->kind == Kind::Array) && t->base && t->base->kind == Kind::Char)
        return p.convert(Expr(t, std::move(x)), p.b.str).code;
    error(*at, "cannot write value of type '" + display_type(t) + "'");
}

static String io(Parser& p, const String& name, const Vec<Expr>& args, const String& ck) {
    bool write = name.starts_with("write");
    String file = write ? "ps_output" : "ps_input";
    String code = "([&](){";
    usize i = 0;
    if (!args.empty() && args[0].type->cpp == "PsFile") {
        if (!args[0].writable()) error(*(args[0].origin ? args[0].origin : p.pos), "expected a text file variable");
        file = p.fresh("pf");
        code += "auto& " + file + "=(" + args[0].code + ");";
        ++i;
    }
    for (; i < args.size(); ++i) {
        const Expr& e = args[i];
        Type* t = e.type;
        if (write) {
            String width;
            String text = format(p, e, code, width);
            code += "ps_write(" + file + "," + text + "," + width + "," + ck + ");";
        } else {
            At at = e.origin ? e.origin : p.pos;
            if (!e.writable()) error(*at, "read requires a variable");
            String dst = e.target();
            if (t->real() || t->kind == Kind::Int) {
                // FPC reads a native-width number before narrowing it to the
                // destination. Reuse assignment conversions, including {$R+}.
                Type* raw = t->real() ? p.b.dbl : t->uns ? p.b.u64 : p.b.i64;
                if (t->cpp == raw->cpp && !t->base) {
                    // A direct output parameter is written even when the
                    // conversion subsequently raises a checked I/O error.
                    code += "ps_read_number(" + file + "," + dst + "," + ck + ");";
                } else {
                    if (e.effect) dst = p.capture(code, e, t, dst, true);
                    Expr number(raw, p.fresh("pn"));
                    code += raw->cpp + " " + number.code + ";ps_read_number(" + file + "," + number.code + "," + ck + ");";
                    code += dst + "=" + p.convert(std::move(number), t).code + ";";
                }
            } else if (t->kind == Kind::Enum) {
                code += "ps_read_enum(" + file + "," + dst + "," + enum_names(t) + "," + ck + ");";
            } else if (t->kind == Kind::Array && t->base->kind == Kind::Char && !t->base->wide) {
                code += "ps_read_chars(" + file + "," + dst + "," + flag(t->low == 0) + "," + ck + ");";
            } else if (t->kind == Kind::Char && t->wide) {
                code += "ps_read_wide(" + file + "," + dst + "," + flag(p.c.units.contains("cwstring")) + "," + ck + ");";
            } else if (t->str() || t->kind == Kind::Char) {
                code += "ps_read(" + file + "," + dst + "," + ck + ");";
            } else error(*at, "cannot read value of type '" + display_type(t) + "'");
        }
    }
    if (name == "writeln") code += "ps_write(" + file + ",PsStr(\"\\n\"),0," + ck + ");";
    if (name == "readln") code += "ps_line(" + file + ",nullptr," + ck + ");";
    return code + "}())";
}

} // namespace intr

// One call of a built-in routine. Each table entry below names the function
// that checks the arguments of a call and writes its code.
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
    const String ck; // argument for the runtime, whether to raise I/O errors
    const bool pc;
    Expr none{};
    Expr& a; // the first argument, if any
    Type* t;
    const String& x;

    Builtin(Parser& parser, const String& routine, Vec<Expr>& arguments, At where)
        : p(parser), c(p.c), b(p.b), pos(p.pos), name(routine), args(arguments), at(where), n(args.size()),
          mode(at->mode), ck(intr::flag(mode.io_check)), pc(mode.pc24), a(n ? args[0] : none), t(a.type), x(a.code) {}

    const Token& site(usize i) const { return *(args[i].origin ? args[i].origin : at); }
    [[noreturn]] void wrong_count() const { error(*at, "wrong number of arguments for '" + name + "'"); }
    Expr convert(Expr e, Type* to) { return p.convert(std::move(e), to); }

    // The code of an argument, as it is needed for the call.
    String as(usize i, Type* to) { return convert(args[i], to).code; }
    String integer(usize i) {
        if (args[i].type->kind == Kind::Proc) return as(i, b.i64);
        if (args[i].type->kind != Kind::Int) error(site(i), "'" + name + "' requires an integer");
        return args[i].code;
    }
    String var(usize i) const {
        if (!args[i].writable() || (args[i].sym && args[i].sym->role == Role::Const && !args[i].sym->typed_const))
            error(site(i), "'" + name + "' requires a variable");
        return args[i].target();
    }
    static String address(const Expr& e) {
        if (e.lvalue) return "&(" + e.code + ")";
        if (e.literal && e.type->str()) return "(" + e.code + ").data()";
        return "ps_const_address(" + e.code + ")";
    }
    enum FileKind { Text, Binary, Any };
    String file(FileKind kind) const {
        const String& cpp = args[0].type->cpp;
        if (kind == Text && cpp != "PsFile") error(site(0), "'" + name + "' requires a text file variable");
        if (kind == Binary && cpp != "PsBinaryFile") error(site(0), "'" + name + "' requires a binary file variable");
        if (!intr::file_type(args[0].type)) error(site(0), "'" + name + "' requires a file variable");
        return var(0);
    }
    void numeric() const {
        if (a.is_type || !(t->real() || t->kind == Kind::Int))
            error(*(a.origin ? a.origin : pos), "expected a numeric value for '" + name + "'");
    }
    Type* text_type() const {
        for (const Expr& e : args)
            if (e.type->wide || e.type == b.pwide) return b.wide;
        return b.str;
    }

    // A call with effects of its own, without a value, or with only those
    // effects that its arguments have.
    Expr result(Type* type, String code) const {
        Expr e(type, std::move(code));
        e.effect = true;
        e.invoked = true;
        e.demand = {0x1c03};
        return e;
    }
    Expr action(String code) const { return result(b.nothing, std::move(code)); }
    Expr pure(Type* type, String code, u16 math_cost = 0) const {
        Expr e(type, std::move(code));
        e.demand = {math_cost, type->real()};
        e.demand.calllike = math_cost != 0;
        for (const Expr& arg : args) {
            e.effect |= arg.effect;
            e.demand.score |= arg.demand.score;
        }
        return e;
    }

    Expr io(), halt(), end_of(), heap_status(), random(), str(), val(), assign(), close(), open();
    Expr position(), seek(), transfer(), assertion(), assigned(), size_of(), type_info();
    Expr default_value(), bounds(), slice(), bit_scan(), arithmetic_shift(), step_variable(), odd();
    Expr upcase(), ordinal(), byte_order(), magnitude(), nearest(), real_function();
    Expr pointer_storage(), lifetime(), allocate(), free_memory(), reallocate(), move(), fill_or_index();
    Expr compare_memory(), critical_section(), interlocked(), set_member(), set_length();
    Expr set_string(), unique_string(), set_code_page(), copy(), delete_range(), insert();
    Expr position_of(), concat(), repeat(), terminated(), utf8();
    Optional<Expr> join_arrays();
};

Expr Builtin::io() {
    return action(intr::io(p, name, args, ck));
}

Expr Builtin::halt() {
    return action("ps_halt(" + (n ? as(0, b.i32) : "ps_exitcode") + ")");
}

Expr Builtin::end_of() {
    String input = n ? file(name == "eof" ? Any : Text) : "ps_input";
    String seek = name.starts_with("seek") ? ",true" : "";
    return result(b.boolean, "ps_eof(" + input + "," + intr::flag(name.ends_with("eoln")) + "," + ck + seek + ")");
}

Expr Builtin::heap_status() {
    Symbol* status = c.system.local("tfpcheapstatus");
    if (!status) p.fail("TFPCHeapStatus is unavailable");
    return result(status->type, "ps_heap_status<" + status->type->cpp + ">()");
}

Expr Builtin::random() {
    if (n && args[0].type->kind == Kind::Int && args[0].type->bytes == 8)
        return result(b.i64, "((int64_t)ps_random((int32_t)(" + args[0].code + ")))");
    return result(n ? b.i32 : b.extended, n ? "ps_random(" + integer(0) + ")" : "ps_random()");
}

Expr Builtin::str() {
    if (!args[1].type->str()) error(site(1), "Str requires a string destination");
    String dst = var(1), code, width;
    if (args[1].effect) dst = p.capture(code, args[1], args[1].type, dst, true);
    String text = intr::format(p, a, code, width, true);
    return action("([&](){" + code + dst + "=" + args[1].type->cpp
        + "(ps_pad(" + text + "," + width + "));}())");
}

Expr Builtin::val() {
    Type* dst = args[1].type;
    if (n == 3 && args[2].type->kind != Kind::Int)
        error(site(2), "Val requires an integer error position");
    if (!dst->real() && dst->kind != Kind::Int && dst->kind != Kind::Enum)
        error(site(1), "Val requires a numeric or enumeration destination");
    String fn = dst->real() ? "ps_val_real" : dst->kind == Kind::Enum ? "ps_val_enum" : "ps_val_integer";
    String call = fn + "(" + as(0, b.str) + "," + var(1);
    if (dst->kind == Kind::Enum) call += "," + intr::enum_names(dst);
    call += ")";
    return action(n == 3 ? "(" + var(2) + "=" + call + ")" : "(void)" + call);
}

Expr Builtin::assign() {
    return action("ps_assign(" + file(Any) + "," + as(1, b.str) + ")");
}

Expr Builtin::close() {
    if (name == "flush") return action("ps_flush(" + file(Text) + "," + ck + ")");
    return action("ps_close(" + file(Any) + "," + ck + ")");
}

Expr Builtin::open() {
    if (t->cpp == "PsBinaryFile" && name != "append") {
        return action("ps_binary_open(" + var(0) + "," + (n == 2 ? as(1,b.i32) : "128")
            + "," + intr::flag(name == "rewrite") + "," + ck + ")");
    }
    if (n != 1) wrong_count();
    String access = name == "reset" ? "rb" : name == "rewrite" ? "wb" : "ab";
    return action("ps_open(" + file(Text) + ",\"" + access + "\"," + ck + ")");
}

Expr Builtin::position() {
    return result(b.i64, "ps_records(" + file(Binary) + "," + intr::flag(name == "filesize") + "," + ck + ")");
}

Expr Builtin::seek() {
    return action("ps_seek(" + file(Binary) + "," + as(1,b.i64) + "," + ck + ")");
}

Expr Builtin::transfer() {
    bool writing = name == "blockwrite";
    String buf = writing ? address(args[1]) : "&(" + var(1) + ")";
    String call = "ps_block(" + file(Binary) + "," + buf + "," + as(2,b.i64)
        + "," + intr::flag(writing) + "," + intr::flag(n == 3) + "," + ck + ")";
    if (n == 4) {
        if (args[3].type->kind != Kind::Int) error(site(3), "'" + name + "' requires an integer result variable");
        call = "(" + var(3) + "=" + call + ")";
    }
    return action(call);
}

Expr Builtin::assertion() {
    if (t->kind == Kind::Proc) a = p.call(std::move(a), {});
    if (a.type->kind != Kind::Bool) error(site(0), "Assert requires a Boolean condition");
    String msg = n == 2 ? as(1, b.str) : "PsStr(\"Assertion failed\")";
    if (!mode.assertions) return action("((void)0)");
    return action("((" + x + ") ? (void)0 : ps_assertion_failed(" + msg + "))");
}

Expr Builtin::assigned() {
    if (a.is_type || !(t->pointer() || t->kind == Kind::Proc || t->kind == Kind::Interface || t->kind == Kind::Dynamic))
        error(*(a.origin ? a.origin : pos), "Assigned requires a pointer, object, procedure or dynamic array");
    if (a.numeric_address) return ordinal_value(b.boolean, a.value != 0, false);
    Expr e = pure(b.boolean, t->kind == Kind::Dynamic ? "((" + x + ").raw()!=nullptr)" : "((" + x + ")!=nullptr)");
    e.static_value = a.is_constant();
    return e;
}

Expr Builtin::size_of() {
    if (t->kind == Kind::Void) return ordinal_value(b.i64, 0, false);
    if (a.literal && !a.typed_text && t->str()) {
        auto units = utf16_literal(a.text);
        i64 size = units.size() == a.text.size() ? max<i64>(1, i64(a.text.size())) : units.size() == 1 ? 2 : 8;
        return ordinal_value(b.i64, size, false);
    }
    i64 bytes = type_bytes(t);
    if (bytes > 0 || t->kind == Kind::Record || t->kind == Kind::Array)
        return ordinal_value(b.i64, bytes, false);
    return Expr(b.i64, "((intptr_t)sizeof(" + t->cpp + "))");
}

Expr Builtin::type_info() {
    if (t == b.extended) t = b.dbl;
    int kind = intr::type_kind(t);
    if (!kind) error(site(0), "no type information available");
    // Every group refers to the same instance of the template.
    String metadata = "ps_typeinfo<" + std::to_string(Words::hash(c.type_key(t))) + "ULL>(" + std::to_string(kind) + "," +
                      quoted(intr::type_name(t));
    if (t->kind == Kind::Enum || t->kind == Kind::Bool) {
        // Metadata escapes the expression. Store its table alongside the
        // type descriptor instead of borrowing a temporary initializer list.
        String names = t->kind == Kind::Bool ? R"({{0,"False"},{1,"True"}})" : intr::enum_names(t);
        return Expr(b.ptr, "([](){static const PsEnumName items[]=" + names + ";return " +
                    metadata + ",items,sizeof(items)/sizeof(items[0]));}())");
    }
    return Expr(b.ptr, metadata + ")");
}

Expr Builtin::default_value() {
    if (!a.is_type) error(site(0), "Default requires a type");
    UnorderedSet<Type*> visited;
    if (intr::file_type(t) || t->kind == Kind::Helper ||
        (t->kind == Kind::Record && !mode.delphi && !intr::default_field(t, visited)))
        error(site(0), "Default does not support '" + display_type(t) + "'");
    if (t->ordinal()) return ordinal_value(t, 0, false);
    if (t->real()) return convert(intr::real_constant(b.extended, x87_from_u64(0, false)), t);
    bool pointer = t->pointer() || (t->kind == Kind::Proc && t->plain_code());
    // Records with operators start as zeros here, without a call.
    if (t->custom_lifetime) return Expr(t, "ps_zeros<" + t->cpp + ">()");
    Expr e(t, pointer ? "((" + t->cpp + ")nullptr)" : t->cpp + "{}");
    e.literal = e.typed_text = t->str();
    e.static_value = pointer || t->kind == Kind::Set || t->kind == Kind::Dynamic || t->kind == Kind::Interface;
    e.numeric_address = pointer || t->kind == Kind::Dynamic || t->kind == Kind::Interface;
    if (p.constant_context && t->kind == Kind::Set) e.text.assign(32, 0);
    return e;
}

Expr Builtin::bounds() {
    bool low = name == "low", length = name == "length";
    if (t == b.set && a.array_constructor) {
        // The context resolves a plain bracket list as an open array,
        // including duplicates and heterogeneous, unevaluated elements.
        i64 size = i64(a.items.size());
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
        i64 size = t->wide || !a.typed_text ? utf16_literal(a.text).size() : a.text.size();
        Type* index = !a.typed_text ? b.i32 : low ? b.u8 : b.i64;
        return ordinal_value(length ? (t->kind == Kind::ShortString ? b.u8 : b.i64) : index, low ? 1 : size, false);
    }
    if (t->ordinal() && !length) return ordinal_value(t, low ? t->low : t->high, false);
    if (t->str() || t->array()) {
        if (low) return t->str() ? ordinal_value(b.u8, 1, false) : ordinal_value(b.i64, 0, false);
        if (a.is_type) error(site(0), "runtime bound requires a value");
        String size = "((" + x + ").size()" + (!length && t->array() ? "-1" : "") + ")";
        auto e = t->kind == Kind::ShortString ? pure(b.u8, "((uint8_t)" + size + ")") : pure(b.i64, size);
        e.demand.score |= t->array() ? 0x1c47 : 0x1c43;
        e.demand.bound = true;
        e.demand.string_length = e.demand.calllike = t->str();
        return e;
    }
    if (length && !a.is_type && t->kind == Kind::Pointer && t->base && t->base->kind == Kind::Char)
        return pure(b.i64, "ps_strlen(" + x + ")");
    error(site(0), "invalid argument for '" + name + "'");
}

Expr Builtin::slice() {
    if (!t->array()) error(site(0), "Slice requires an array and an element count");
    Type* view = c.array(Kind::Open, t->base);
    if (args[1].type->kind == Kind::Proc) args[1] = convert(std::move(args[1]), b.i64);
    Expr slice = pure(view, "ps_slice(" + view->cpp + "(" + x + ")," + integer(1) + ","
        + intr::flag(mode.range_check) + ")");
    slice.writable_view = a.writable() || a.writable_view;
    slice.slice = true;
    slice.origin = at;
    slice.items = std::move(args);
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
    return pure(output, "((" + output->cpp + ")ps_bit_scan(" + value.code + "," + intr::flag(reverse) + "))");
}

Expr Builtin::arithmetic_shift() {
    Type* target = name == "sarshortint" ? b.i8 : name == "sarsmallint" ? b.i16 : name == "sarlongint" ? b.i32 : b.i64;
    int mask = 8 * target->bytes - 1;
    Expr v = convert(a, target);
    String shift = n == 1 ? "1" : integer(1);
    if (v.constant && (n == 1 || args[1].constant))
        return ordinal_value(target, v.value >> (n == 1 ? 1 : args[1].value & mask), false);
    if (n == 2) shift = "((" + shift + ")&" + std::to_string(mask) + ")";
    return pure(target, "((" + target->cpp + ")((" + v.code + ")>>" + shift + "))");
}

Expr Builtin::step_variable() {
    String delta = n == 2 ? integer(1) : "1";
    String op = name == "inc" ? "+=" : "-=";
    String dst = var(0);
    if (t == b.ptr) dst = "((char*&)" + dst + ")";
    else if (t->kind != Kind::Pointer && !t->ordinal()) error(site(0), "expected ordinal or pointer variable");
    if (t->ordinal() && t->bytes < 8 && pos->mode.range_check) {
        String change = name == "inc" ? "ps_ordinal(" : "-ps_ordinal(";
        return action("ps_step(" + dst + "," + change + delta + ")," + std::to_string(t->low) + ","
            + std::to_string(t->high) + ")");
    }
    // Narrower integers step in a register that has room for the result.
    if (intr::checked_width(t, pos->mode))
        return action("ps_checked_step(" + dst + "," + delta + (name == "inc" ? ",false)" : ",true)"));
    return action("((" + dst + ")" + op + "(" + delta + "))");
}

Expr Builtin::odd() {
    if (a.is_type || t->kind != Kind::Int) error(*(a.origin ? a.origin : pos), "Odd requires an integer");
    if (a.constant) return ordinal_value(b.boolean, a.value & 1, false);
    return pure(b.boolean, "((" + x + ")&1)");
}

Expr Builtin::upcase() {
    if (t->str()) {
        if (t->wide) return pure(b.wide, "ps_wide_upper(" + x + ")");
        return pure(b.str, "ps_upper_case(" + as(0, b.str) + ")");
    }
    if (t->kind != Kind::Char) error(site(0), "UpCase requires a character or string");
    return pure(t, t->wide ? "ps_wide_case(" + x + ",true)" : "ps_upcase(" + x + ")");
}

// Ord and Chr change the type, Succ and Pred the value.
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
        // Pred/Succ on an integer constant produces a new integer
        // literal. Only a runtime operand keeps its original width.
        __int128 n = t->uns ? __int128(u64(a.value)) : a.value;
        return c.integer_literal(a.origin ? a.origin : pos, n + step);
    }
    if (step && a.constant && t->kind != Kind::Int && (step > 0 ? a.value >= t->high : a.value <= t->low))
        error(*(a.origin ? a.origin : pos), "constant outside range of '" + display_type(t) + "'");
    if (step && t->ordinal() && t->bytes < 8 && pos->mode.range_check && !a.constant)
        return pure(to, "ps_checked_cast<" + to->cpp + ">(ps_ordinal(" + x + ")" + (step == 1 ? "+1," : "-1,")
            + std::to_string(t->low) + "," + std::to_string(t->high) + ")");
    if (a.constant) return ordinal_value(to, i64(u64(a.value) + u64(step)), false);
    if (step && intr::checked_width(t, pos->mode))
        return pure(to, String(step > 0 ? "ps_checked_add<" : "ps_checked_sub<") + to->cpp + ">(" + x + ",1)");
    String v = t == b.ch ? "((unsigned char)(" + x + "))" : "(" + x + ")";
    return pure(to, "((" + to->cpp + ")(" + v + (step ? step == 1 ? "+1" : "-1" : "") + "))");
}

Expr Builtin::byte_order() {
    if (t->kind != Kind::Int) error(site(0), "expected an integer value");
    // All current targets are little-endian. Preserve the conversion
    // as an rvalue, including when assigned back to its input.
    if (a.constant) return a;
    return pure(t, "((" + t->cpp + ")(" + x + "))");
}

Expr Builtin::magnitude() {
    numeric();
    if (a.real) if (auto folded = intr::fold_real(b, name, *a.real, pc)) return *folded;
    if (t->currency) return pure(t, "ps_" + name + "(" + x + ")", 1);
    Type* r = t->ordinal() && t->bytes < 4 ? b.i32 : t == b.u32 && !pos->mode.integer32 ? b.i64 : t;
    if (a.constant) {
        u64 v = u64(a.value);
        if (name == "sqr") v *= v;
        else if (!t->uns && a.value < 0) v = 0 - v;
        return ordinal_value(r, i64(v), false);
    }
    if (pc && name == "sqr" && t->real())
        return pure(r, (mode.compact ? "ps_pc_shared_sqr((" : "ps_pc_sqr((") + x + "))", 1);
    String fn = name == "sqr" ? "ps_sqr" : intr::checked_width(r, pos->mode) ? "ps_checked_abs" : "ps_abs";
    return pure(r, fn + "((" + r->cpp + ")(" + x + "))", name == "abs" && !t->real() ? 0xcc0 : 1);
}

Expr Builtin::nearest() {
    numeric();
    if (a.real) if (auto folded = intr::fold_real(b, name, *a.real, pc)) return *folded;
    if (t->kind == Kind::Int) return convert(a, b.i64); // exact, unlike a Double
    return pure(b.i64, "ps_" + name + "(" + x + ")", 0x1c03);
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
    if (t->currency && (name == "int" || name == "frac")) return pure(t, "ps_" + name + "(" + x + ")", 1);
    String fn;
    if (pc && name == "sqrt")
        return pure(b.extended, (mode.compact ? "ps_pc_shared_sqrt((" : "ps_pc_sqrt((") + x + "))", 1);
    if (pc && (name == "exp" || name == "frac")) fn = "ps_pc_" + name;
    else if (name == "frac") fn = "ps_frac";
    else if (name == "int") fn = "std::trunc";
    else if (name == "arctan") fn = "std::atan";
    else if (name == "ln") fn = "std::log";
    else fn = "std::" + name;
    // A finite binary80 input outside the Double exponent range must
    // saturate here. Sending an infinity to the PC24 helper would
    // instead select the nonfinite-input NaN case.
    if (pc && name == "exp" && a.real && !a.real->top_exponent() && std::isinf(x87_to_f64(*a.real)))
        return Expr(b.extended, a.real->se & 0x8000 ? "0.0" : "__builtin_huge_val()");
    String tail;
    if (pc && name == "exp" && a.real)
        tail = "," + real_code(real_residual(*a.real, x87_to_f64(*a.real)));
    // The square root of a Single is one too.
    if (!pc && name == "sqrt" && t->real() && t->bytes == 4 && !a.real) return pure(b.single, "std::sqrt(" + x + ")", 1);
    return pure(b.extended, fn + "((double)(" + x + ")" + tail + ")", 1);
}

Expr Builtin::pointer_storage() {
    if (name == "dispose" && t == b.ptr) return action("ps_dealloc(" + x + ")");
    if (t->kind != Kind::Pointer || !t->base || t == b.ptr) error(site(0), "typed pointer expected");
    if (name == "new" && (a.is_type || n == 2)) {
        String create = "ps_new<" + t->base->cpp + ">()";
        if (n == 1) return result(t, create);
        const String& object = args[1].receiver;
        create = "auto " + object + "=" + create + ";" + args[1].code + ";";
        if (a.is_type) return result(t, "([&](){" + create + "return " + object + ";}())");
        return action("([&](){" + create + var(0) + "=" + object + ";}())");
    }
    if (n == 2) {
        const String& object = args[1].receiver;
        return action("([&](){auto " + object + "=(" + x + ");" + args[1].code + ";ps_dispose(" + object + ");}())");
    }
    if (name == "new") return action("(" + var(0) + "=ps_new<" + t->base->cpp + ">())");
    if (t->base->kind == Kind::Array && t->base->releases_interfaces)
        return action("ps_dispose_ordered(" + x + ")");
    return action("ps_dispose(" + x + ")");
}

// Initialize and Finalize work on the managed parts of any variable, for
// storage that did not come from New or a declaration.
static void change_lifetime(Type* t, const String& x, bool start, String& out) {
    if (!t->managed) return;
    if (t->custom_lifetime) out += x + (start ? ".ps_start();" : ".ps_finish();");
    else if (t->kind == Kind::Record) {
        if (t->base) change_lifetime(t->base, x, start, out);
        for (auto* f : t->fields) change_lifetime(f->type, x + "." + f->cpp, start, out);
    } else out += start ? "::new((void*)&" + x + ")" + t->cpp + "();" : x + ".ps_clear();";
}

Expr Builtin::lifetime() {
    String variable = var(0), body;
    change_lifetime(t, "ps_item", name == "initialize", body);
    return action("ps_each(&(" + variable + ")," + (n == 2 ? integer(1) : "1") + ",[](" + t->cpp + "& ps_item){" + body + "})");
}

Expr Builtin::allocate() {
    String memory = name == "getmem" ? "ps_malloc(" + integer(n - 1) + ")" : "ps_calloc(1," + integer(0) + ")";
    if (n == 1) return result(b.ptr, memory);
    if (t->kind != Kind::Pointer) error(site(0), "GetMem requires a pointer variable");
    return action("(" + var(0) + "=(" + t->cpp + ")" + memory + ")");
}

Expr Builtin::free_memory() {
    return result(b.i64, "ps_free_mem(" + as(0, b.ptr) + (n == 2 ? "," + integer(1) : "") + ")");
}

Expr Builtin::reallocate() {
    if (t->kind != Kind::Pointer) error(site(0), "ReAllocMem requires a pointer variable");
    return result(t, "ps_realloc(" + var(0) + "," + integer(1) + ")");
}

Expr Builtin::move() {
    return action("ps_move(" + address(a) + ",&(" + var(1) + ")," + integer(2) + ")");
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
    String value = (name == "fillchar" && (k == Kind::Bool || k == Kind::Char)) || name == "indexchar"
        ? args[2].code : as(2, item);
    String params = "," + integer(1) + "," + value + ")";
    if (!fill) return pure(b.i64, "ps_index<" + item->cpp + ">(" + address(a) + params);
    String fn = item == b.u8 ? "ps_fill" : "ps_fill_words<" + item->cpp + ">";
    return action(fn + "(&(" + var(0) + ")" + params);
}

Expr Builtin::compare_memory() {
    String fn = name == "comparedword" ? "ps_compare_words<uint32_t>" :
                name == "compareword" ? "ps_compare_words<uint16_t>" : "ps_compare_byte";
    return pure(b.i64, fn + "(" + address(a) + "," + address(args[1]) + "," + integer(2) + ")");
}

Expr Builtin::critical_section() {
    if (t != c.system.local("trtlcriticalsection")->type)
        error(site(0), "expected a TRTLCriticalSection variable");
    String lock = "(" + var(0) + ").";
    if (name == "initcriticalsection") return action(lock + "init()");
    if (name == "donecriticalsection") return action(lock + "done()");
    if (name == "entercriticalsection") return action(lock + "lock->lock()");
    if (name == "leavecriticalsection") return action(lock + "lock->unlock()");
    return result(b.i32, "((int)" + lock + "lock->try_lock())");
}

Expr Builtin::interlocked() {
    bool compare = name == "interlockedcompareexchange";
    if (t->kind != Kind::Pointer && !(t->kind == Kind::Int && t->bytes == 4))
        error(site(0), "expected a 32-bit integer or pointer variable");
    if (compare)
        return result(t, "ps_compare_exchange<" + t->cpp + ">(" + var(0) + "," + as(1, t) + "," + as(2, t) + ")");
    String fn = name == "interlockedincrement" ? "__atomic_add_fetch" : "__atomic_sub_fetch";
    return result(t, fn + "(&(" + var(0) + "),1,__ATOMIC_SEQ_CST)");
}

Expr Builtin::set_member() {
    if (t->kind != Kind::Set) error(site(0), "set variable required");
    String item = as(1, t->base);
    if (t->base->kind == Kind::Char && t->base->bytes == 1) item = "(unsigned char)(" + item + ")";
    return action("(" + var(0) + ")." + (name == "include" ? "add(" : "remove(") + item + ")");
}

Expr Builtin::set_length() {
    if (n > 2 && t->str()) error(*at, "invalid number of dimensions for SetLength");
    if (!t->str() && t->kind != Kind::Dynamic) error(site(0), "SetLength requires a string or dynamic array");
    String dims;
    Type* d = t;
    for (usize i = 1; i < n; ++i) {
        if (i > 1 && (!d || d->kind != Kind::Dynamic)) error(site(i), "too many dimensions for SetLength");
        d = d->base;
        if (i != 1) dims += ",";
        dims += integer(i);
    }
    return action("(" + var(0) + ").resize(" + dims + ")");
}

Expr Builtin::set_string() {
    if (!t->str()) error(site(0), "SetString requires a string variable");
    Type* src = args[1].type;
    String ptr = args[1].code;
    if (src->str() || src->kind == Kind::Char) {
        src = src->wide ? b.pwide : b.pchar;
        ptr = as(1, src);
    }
    if (src != b.ptr && src != b.nil && !args[1].untyped_address &&
        !((src->kind == Kind::Pointer || src->kind == Kind::Array) && src->base->kind == Kind::Char))
        error(site(1), "SetString requires a character pointer or character array");
    if (src->kind == Kind::Array) ptr = "(" + ptr + ").data()";
    if ((src->kind == Kind::Pointer || src->kind == Kind::Array) &&
        src->base->kind == Kind::Char && src->base->wide != t->wide) {
        // Count is in source characters. Decode only those bytes/units,
        // including any embedded NULs, before converting to the target.
        return action("ps_set_transcoded(" + var(0) + "," + ptr + "," + integer(2) + ")");
    }
    return action("ps_setstring(" + var(0) + "," + ptr + "," + integer(2) + ")");
}

Expr Builtin::unique_string() {
    if (t->kind != Kind::String) error(site(0), "UniqueString requires a managed string variable");
    return action("ps_unique(" + var(0) + ")");
}

Expr Builtin::set_code_page() {
    if (t->kind != Kind::String || t->wide) error(site(0), "SetCodePage requires a byte string variable");
    return action("ps_set_code_page(" + var(0) + "," + as(1, b.u16) + ","
        + (n == 3 ? as(2, b.boolean) : "true") + ")");
}

Expr Builtin::copy() {
    Type* ret = t;
    String source = x;
    if (t->array()) {
        if (t->kind != Kind::Dynamic) ret = c.array(Kind::Dynamic, t->base);
    } else if (!t->str() || t->kind == Kind::ShortString) {
        ret = t->wide ? b.wide : b.str;
        source = as(0, ret);
    }
    String start = n > 1 ? integer(1) : t->array() ? "0" : "1";
    return pure(ret, "ps_copy(" + source + "," + start + (n > 2 ? "," + integer(2) : "") + ")");
}

Expr Builtin::delete_range() {
    if (!t->str() && t->kind != Kind::Dynamic) error(site(0), "Delete requires a string or dynamic array");
    return action("ps_delete(" + var(0) + "," + integer(1) + "," + integer(2) + ")");
}

Expr Builtin::insert() {
    Type* dst = args[1].type;
    if (!dst->str() && dst->kind != Kind::Dynamic) error(site(1), "Insert requires a string or dynamic array");
    Type* elem = dst->kind == Kind::Dynamic ? dst->base : dst->wide ? b.wide : b.str;
    return action("ps_insert(" + as(0, elem) + "," + var(1) + "," + integer(2) + ")");
}

Optional<Expr> Builtin::join_arrays() {
    auto array = std::ranges::find_if(args, [](const Expr& e) { return e.type->kind == Kind::Dynamic; });
    if (array == args.end()) return {};
    Type* type = array->type;
    // Read the operands from left to right, before joining any.
    String prefix, code;
    bool sequence = std::ranges::any_of(args, [](const Expr& e) { return e.effect; });
    for (usize i = 0; i < n; ++i) {
        Expr part = convert(args[i], type);
        String value = sequence ? p.capture(prefix, part, type, part.code) : part.code;
        code = i ? "ps_concat(" + code + "," + value + ")" : value;
    }
    return pure(type, prefix.empty() ? code : p.sequenced(prefix, code));
}

Expr Builtin::position_of() {
    Type* s = text_type();
    return pure(b.i64, "ps_pos(" + as(0, s) + "," + as(1, s) + (n > 2 ? "," + integer(2) : "") + ")");
}

Expr Builtin::concat() {
    if (auto joined = join_arrays()) return std::move(*joined);
    Type* s = text_type();
    // Two operands are only read by the join. From three on, each keeps
    // the value it had before the next one was evaluated.
    if (n == 1) return pure(s, as(0, s));
    if (n == 2) return pure(s, "ps_concat(" + as(0, s) + "," + as(1, s) + ")");
    Expr sum = convert(args[0], s);
    for (usize i = 1; i < n; ++i) sum = p.concatenate(std::move(sum), args[i], s);
    return sum;
}

Expr Builtin::repeat() {
    Type* ch = t->wide || (a.literal && t->str()) ? b.wch : b.ch;
    return pure(ch->wide ? b.wide : b.str, "ps_repeat((" + ch->cpp + ")(" + as(0, ch)
        + ")," + integer(1) + ")");
}

Expr Builtin::terminated() {
    bool wide = name == "widechartostring" || t->wide ||
        ((t->kind == Kind::Pointer || t->kind == Kind::Array) && t->base && t->base->kind == Kind::Char && t->base->wide);
    // A full fixed array or ShortString need not be NUL terminated.
    String chars = t->kind == Kind::Array || t->kind == Kind::ShortString ||
            (t->kind == Kind::Pointer && t->base->kind == Kind::Char && t->base->wide != wide)
        ? "(" + as(0, wide ? b.wide : b.str) + ").data()" : as(0, wide ? b.pwide : b.pchar);
    if (name == "strlen") return pure(b.i64, "ps_strlen(" + chars + ")");
    return pure(b.str, "PsStr(PsWide(" + chars + "))");
}

Expr Builtin::utf8() {
    // The operation names the encoding, whatever the default code page
    // is or a narrow operand is marked with.
    bool encode = name == "utf8encode";
    if (a.literal && t->str()) {
        Expr text = convert(a, encode ? b.str : b.wide);
        text.typed_text = encode;
        return text;
    }
    if (encode) return pure(b.str, "ps_utf8_encode(" + as(0, wide_text(t) ? b.wide : b.str) + ")");
    return pure(b.wide, "ps_utf8_decode(" + as(0, b.str) + ")");
}

// Every built-in with the number of arguments it takes.
struct BuiltinEntry {
    u8 least, most;
    Expr (*emit)(Builtin&);
};
static const UnorderedMap<StringView, BuiltinEntry>& builtins() {
    constexpr u8 any = 255;
#define PS_CALL(member) [](Builtin& f) { return f.member(); }
#define PS_VALUE(value) [](Builtin& f) -> Expr { return value; }
    static const UnorderedMap<StringView, BuiltinEntry> table = {
        {"read", {0, any, PS_CALL(io)}},
        {"readln", {0, any, PS_CALL(io)}},
        {"write", {0, any, PS_CALL(io)}},
        {"writeln", {0, any, PS_CALL(io)}},
        {"halt", {0, 1, PS_CALL(halt)}},
        {"eof", {0, 1, PS_CALL(end_of)}},
        {"eoln", {0, 1, PS_CALL(end_of)}},
        {"seekeof", {0, 1, PS_CALL(end_of)}},
        {"seekeoln", {0, 1, PS_CALL(end_of)}},
        {"getfpcheapstatus", {0, 0, PS_CALL(heap_status)}},
        {"random", {0, 1, PS_CALL(random)}},
        {"str", {2, 2, PS_CALL(str)}},
        {"val", {2, 3, PS_CALL(val)}},
        {"assign", {2, 2, PS_CALL(assign)}},
        {"assignfile", {2, 2, PS_CALL(assign)}},
        {"close", {1, 1, PS_CALL(close)}},
        {"closefile", {1, 1, PS_CALL(close)}},
        {"flush", {1, 1, PS_CALL(close)}},
        {"reset", {1, 2, PS_CALL(open)}},
        {"rewrite", {1, 2, PS_CALL(open)}},
        {"append", {1, 1, PS_CALL(open)}},
        {"filepos", {1, 1, PS_CALL(position)}},
        {"filesize", {1, 1, PS_CALL(position)}},
        {"seek", {2, 2, PS_CALL(seek)}},
        {"blockread", {3, 4, PS_CALL(transfer)}},
        {"blockwrite", {3, 4, PS_CALL(transfer)}},
        {"assert", {1, 2, PS_CALL(assertion)}},
        {"assigned", {1, 1, PS_CALL(assigned)}},
        {"sizeof", {1, 1, PS_CALL(size_of)}},
        {"typeinfo", {1, 1, PS_CALL(type_info)}},
        {"default", {1, 1, PS_CALL(default_value)}},
        {"length", {1, 1, PS_CALL(bounds)}},
        {"low", {1, 1, PS_CALL(bounds)}},
        {"high", {1, 1, PS_CALL(bounds)}},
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
        {"inc", {1, 2, PS_CALL(step_variable)}},
        {"dec", {1, 2, PS_CALL(step_variable)}},
        {"odd", {1, 1, PS_CALL(odd)}},
        {"upcase", {1, 1, PS_CALL(upcase)}},
        {"ord", {1, 1, PS_CALL(ordinal)}},
        {"chr", {1, 1, PS_CALL(ordinal)}},
        {"succ", {1, 1, PS_CALL(ordinal)}},
        {"pred", {1, 1, PS_CALL(ordinal)}},
        {"ntole", {1, 1, PS_CALL(byte_order)}},
        {"leton", {1, 1, PS_CALL(byte_order)}},
        {"abs", {1, 1, PS_CALL(magnitude)}},
        {"sqr", {1, 1, PS_CALL(magnitude)}},
        {"round", {1, 1, PS_CALL(nearest)}},
        {"trunc", {1, 1, PS_CALL(nearest)}},
        {"sin", {1, 1, PS_CALL(real_function)}},
        {"cos", {1, 1, PS_CALL(real_function)}},
        {"arctan", {1, 1, PS_CALL(real_function)}},
        {"ln", {1, 1, PS_CALL(real_function)}},
        {"exp", {1, 1, PS_CALL(real_function)}},
        {"int", {1, 1, PS_CALL(real_function)}},
        {"frac", {1, 1, PS_CALL(real_function)}},
        {"sqrt", {1, 1, PS_CALL(real_function)}},
        {"initialize", {1, 2, PS_CALL(lifetime)}},
        {"finalize", {1, 2, PS_CALL(lifetime)}},
        {"new", {1, 2, PS_CALL(pointer_storage)}},
        {"dispose", {1, 2, PS_CALL(pointer_storage)}},
        {"getmem", {1, 2, PS_CALL(allocate)}},
        {"allocmem", {1, 1, PS_CALL(allocate)}},
        {"freemem", {1, 2, PS_CALL(free_memory)}},
        {"reallocmem", {2, 2, PS_CALL(reallocate)}},
        {"move", {3, 3, PS_CALL(move)}},
        {"fillchar", {3, 3, PS_CALL(fill_or_index)}},
        {"fillbyte", {3, 3, PS_CALL(fill_or_index)}},
        {"fillword", {3, 3, PS_CALL(fill_or_index)}},
        {"filldword", {3, 3, PS_CALL(fill_or_index)}},
        {"fillqword", {3, 3, PS_CALL(fill_or_index)}},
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
        {"interlockedincrement", {1, 1, PS_CALL(interlocked)}},
        {"interlockeddecrement", {1, 1, PS_CALL(interlocked)}},
        {"interlockedcompareexchange", {3, 3, PS_CALL(interlocked)}},
        {"include", {2, 2, PS_CALL(set_member)}},
        {"exclude", {2, 2, PS_CALL(set_member)}},
        {"setlength", {2, any, PS_CALL(set_length)}},
        {"setstring", {3, 3, PS_CALL(set_string)}},
        {"uniquestring", {1, 1, PS_CALL(unique_string)}},
        {"setcodepage", {2, 3, PS_CALL(set_code_page)}},
        {"copy", {1, 3, PS_CALL(copy)}},
        {"delete", {3, 3, PS_CALL(delete_range)}},
        {"insert", {3, 3, PS_CALL(insert)}},
        {"pos", {2, 3, PS_CALL(position_of)}},
        {"concat", {1, any, PS_CALL(concat)}},
        {"stringofchar", {2, 2, PS_CALL(repeat)}},
        {"strlen", {1, 1, PS_CALL(terminated)}},
        {"widechartostring", {1, 1, PS_CALL(terminated)}},
        {"utf8encode", {1, 1, PS_CALL(utf8)}},
        {"utf8decode", {1, 1, PS_CALL(utf8)}},
        {"ioresult", {0, 0, PS_VALUE(f.result(f.b.u16, "ps_ioresult()"))}},
        {"paramcount", {0, 0, PS_VALUE(Expr(f.b.i32, "(ps_argc-1)"))}},
        {"paramstr", {1, 1, PS_VALUE(f.result(f.b.str, "ps_param(" + f.as(0, f.b.i32) + ")"))}},
        {"getcurrentthreadid", {0, 0, PS_VALUE(Expr(f.b.u64, "((uintptr_t)pthread_self())"))}},
        {"getprocessid", {0, 0, PS_VALUE(Expr(f.b.i32, "getpid()"))}},
        {"hinstance", {0, 0, PS_VALUE(Expr(f.b.u64, "uint64_t(0)"))}},
        {"pi", {0, 0, PS_VALUE(intr::real_constant(f.b.extended, real_literal("3.14159265358979323846")))}},
        {"randomize", {0, 0, PS_VALUE(f.action("ps_randomize()"))}},
        {"exceptobject", {0, 0, PS_VALUE(Expr(f.b.object, "(ps_except_active ? ps_except_active->object : nullptr)"))}},
        {"exceptaddr", {0, 0, PS_VALUE(Expr(f.b.ptr, "(ps_except_active ? ps_except_active->address : nullptr)"))}},
        {"exceptframes", {0, 0, PS_VALUE(Expr(f.c.pointer(f.b.ptr), "((void**)nullptr)"))}},
        {"exceptframecount", {0, 0, PS_VALUE(Expr(f.b.i32, "0"))}},
        {"dumpexceptionbacktrace", {1, 1, PS_VALUE(f.action("ps_dump_exception(" + f.file(Builtin::Text) + ")"))}},
        {"ismanagedtype", {1, 1, PS_VALUE(ordinal_value(f.b.boolean, intr::holds_references(f.t), false))}},
        {"gettypekind", {1, 1, PS_VALUE(ordinal_value(f.c.system.local("ttypekind")->type, intr::type_kind(f.t), false))}},
        {"setmultibyteconversioncodepage", {1, 1, PS_VALUE(f.action("(ps_default_codepage=" + f.as(0, f.b.u16) + ")"))}},
        {"stringcodepage", {1, 1, PS_VALUE(f.pure(f.b.u16, "ps_string_code_page(" + f.as(0, f.t->wide ? f.b.wide : f.b.str) + ")"))}},
    };
#undef PS_CALL
#undef PS_VALUE
    return table;
}

bool is_intrinsic(StringView name) { return builtins().contains(name); }

Expr Parser::intrinsic(const String& name, Vec<Expr> args, At at) {
    auto entry = builtins().find(name);
    if (entry == builtins().end()) fail("unknown intrinsic '" + name + "'");
    const auto& [least, most, emit] = entry->second;
    Builtin call(*this, name, args, at ? at : pos);
    // Type inquiries are special forms. In a value position a type's C++
    // spelling must never be treated as an expression by a runtime helper.
    bool inquiry = name == "sizeof" || name == "typeinfo" || name == "ismanagedtype" || name == "gettypekind" ||
                   name == "default" || name == "low" || name == "high" || name == "length" || name == "new";
    if (!inquiry) for (usize i = 0; i < args.size(); ++i) {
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
