// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

bool is_intrinsic(StringView name) {
    static const UnorderedSet<StringView> names = {
        "read", "readln", "write", "writeln", "str", "val", "assign", "assignfile", "reset", "rewrite", "append",
        "close", "closefile", "eof", "eoln", "seekeof", "seekeoln", "flush", "ioresult", "halt", "paramstr", "paramcount",
        "blockread", "blockwrite", "filepos", "filesize", "seek",
        "exceptobject", "exceptaddr", "exceptframes", "exceptframecount", "dumpexceptionbacktrace",
        "assert", "assigned", "sizeof", "typeinfo", "ismanagedtype", "gettypekind", "default", "low", "high",
        "inc", "dec", "ord", "chr", "succ", "pred", "odd", "abs", "sqr", "round", "trunc", "sqrt",
        "sarshortint", "sarsmallint", "sarlongint", "sarint64", "slice",
        "bsfbyte", "bsfword", "bsfdword", "bsfqword", "bsrbyte", "bsrword", "bsrdword", "bsrqword",
        "sin", "cos", "arctan", "ln", "exp", "pi", "int", "frac", "random", "randomize",
        "getmem", "allocmem", "freemem", "reallocmem", "move", "new", "dispose",
        "fillchar", "fillbyte", "fillword", "filldword", "fillqword",
        "indexchar", "indexbyte", "indexword", "indexdword", "indexqword",
        "comparechar", "comparebyte", "compareword", "comparedword",
        "initcriticalsection", "donecriticalsection", "entercriticalsection", "leavecriticalsection",
        "tryentercriticalsection", "interlockedincrement", "interlockeddecrement", "interlockedcompareexchange",
        "length", "setlength", "copy", "delete", "insert", "pos", "setstring", "uniquestring", "concat",
        "include", "exclude", "stringofchar", "upcase", "strlen",
        "utf8encode", "utf8decode", "widechartostring", "ntole", "leton", "getfpcheapstatus",
        "getcurrentthreadid", "getprocessid", "hinstance", "setcodepage", "stringcodepage", "setmultibyteconversioncodepage"
    };
    return names.contains(name);
}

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
static Optional<Expr> fold_real(Builtins& b, const String& name, X87Bits v, bool x87) {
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

Expr Parser::intrinsic(const String& name, Vec<Expr> args, At at) {
    using intr::flag;
    usize n = args.size();
    if (!at) at = pos;
    auto site = [&](usize i) -> const Token& { return *(args[i].origin ? args[i].origin : at); };
    auto count = [&](usize lo, usize hi) {
        if (n < lo || n > hi) error(*at, "wrong number of arguments for '" + name + "'");
    };
    auto exact = [&](usize k) { count(k, k); };
    auto var = [&](usize i) {
        if (!args[i].writable() || (args[i].sym && args[i].sym->role == Role::Const
                && !args[i].sym->typed_const)) error(site(i), "'" + name + "' requires a variable");
        return args[i].target();
    };
    auto result = [&](Type* t, String code) {
        Expr e(t, std::move(code));
        e.effect = true;
        e.invoked = true;
        e.demand = {0x1c03};
        return e;
    };
    auto action = [&](String code) { return result(b.nothing, std::move(code)); };
    auto as = [&](usize i, Type* t) { return convert(args[i], t).code; };
    auto integer = [&](usize i) {
        if (args[i].type->kind == Kind::Proc) return as(i, b.i64);
        if (args[i].type->kind != Kind::Int) error(site(i), "'" + name + "' requires an integer");
        return args[i].code;
    };
    enum class FileKind { Text, Binary, Any };
    auto file = [&](FileKind kind) {
        const String& cpp = args[0].type->cpp;
        if (kind == FileKind::Text && cpp != "PsFile") error(site(0), "'" + name + "' requires a text file variable");
        if (kind == FileKind::Binary && cpp != "PsBinaryFile") error(site(0), "'" + name + "' requires a binary file variable");
        if (!intr::file_type(args[0].type)) error(site(0), "'" + name + "' requires a file variable");
        return var(0);
    };
    auto address = [](const Expr& e) {
        if (e.lvalue) return "&(" + e.code + ")";
        if (e.literal && e.type->str()) return "(" + e.code + ").data()";
        return "ps_const_address(" + e.code + ")";
    };
    const Mode& mode = at->mode;
    String ck = flag(mode.io_check);
    bool pc = mode.pc24;
    // Type inquiries are special forms. In a value position a type's C++
    // spelling must never be treated as an expression by a runtime helper.
    bool inquiry = name == "sizeof" || name == "typeinfo" || name == "ismanagedtype" || name == "gettypekind" || name == "default" ||
                   name == "low" || name == "high" || name == "length" || name == "new";
    if (!inquiry) for (usize i = 0; i < n; ++i) {
        if (args[i].is_type && args[i].type->kind != Kind::Class)
            error(site(i), "expected a value for '" + name + "', got a type");
        if (args[i].type == b.nothing)
            error(site(i), "a procedure does not return a value");
    }
    if (name == "write" || name == "writeln" || name == "read" || name == "readln")
        return action(intr::io(*this, name, args, ck));
    if (name == "halt") { count(0, 1); return action("ps_halt(" + (n ? as(0, b.i32) : "ps_exitcode") + ")"); }
    if (name == "ioresult") { exact(0); return result(b.u16, "ps_ioresult()"); }
    if (name == "eof" || name == "eoln" || name == "seekeof" || name == "seekeoln") {
        count(0, 1);
        String input = n ? file(name == "eof" ? FileKind::Any : FileKind::Text) : "ps_input";
        String seek = name.starts_with("seek") ? ",true" : "";
        return result(b.boolean, "ps_eof(" + input + "," + flag(name.ends_with("eoln")) + "," + ck + seek + ")");
    }
    if (name == "paramcount") { exact(0); return Expr(b.i32, "(ps_argc-1)"); }
    if (name == "getcurrentthreadid") { exact(0); return Expr(b.u64, "((uintptr_t)pthread_self())"); }
    if (name == "hinstance") { exact(0); return Expr(b.u64, "uint64_t(0)"); }
    if (name == "getprocessid") { exact(0); return Expr(b.i32, "getpid()"); }
    if (name == "getfpcheapstatus") {
        exact(0);
        Symbol* status = c.system.local("tfpcheapstatus");
        if (!status) fail("TFPCHeapStatus is unavailable");
        return result(status->type, "ps_heap_status<" + status->type->cpp + ">()");
    }
    if (name == "exceptobject") { exact(0); return Expr(b.object, "(ps_except_active ? ps_except_active->object : nullptr)"); }
    if (name == "exceptaddr") { exact(0); return Expr(b.ptr, "(ps_except_active ? ps_except_active->address : nullptr)"); }
    // ExceptFrames excludes the raise site. The current exception carrier
    // has that site in ExceptAddr and no additional unwind frames.
    if (name == "exceptframes") { exact(0); return Expr(c.pointer(b.ptr), "((void**)nullptr)"); }
    if (name == "exceptframecount") { exact(0); return Expr(b.i32, "0"); }
    if (name == "pi") { exact(0); return intr::real_constant(b.extended, real_literal("3.14159265358979323846")); }
    if (name == "randomize") { exact(0); return action("ps_randomize()"); }
    if (name == "random") {
        count(0, 1);
        if (n && args[0].type->kind == Kind::Int && args[0].type->bytes == 8)
            return result(b.i64, "((int64_t)ps_random((int32_t)(" + args[0].code + ")))");
        return result(n ? b.i32 : b.extended, n ? "ps_random(" + integer(0) + ")" : "ps_random()");
    }

    if (!n) error(*at, "missing argument to '" + name + "'");
    Expr& a = args[0];
    Type* t = a.type;
    const String& x = a.code;
    auto pure = [&](Type* out, String code, u16 math_cost = 0) {
        Expr e(out, std::move(code));
        e.demand = {math_cost, out->real()};
        e.demand.calllike = math_cost != 0;
        for (const Expr& arg : args) {
            e.effect |= arg.effect;
            e.demand.score |= arg.demand.score;
        }
        return e;
    };
    if (name == "paramstr") { exact(1); return result(b.str, "ps_param(" + as(0,b.i32) + ")"); }
    if (name == "str") {
        exact(2);
        if (!args[1].type->str()) error(site(1), "Str requires a string destination");
        String dst = var(1), code, width;
        if (args[1].effect) dst = capture(code, args[1], args[1].type, dst, true);
        String text = intr::format(*this, a, code, width, true);
        return action("([&](){" + code + dst + "=" + args[1].type->cpp
            + "(ps_pad(" + text + "," + width + "));}())");
    }
    if (name == "val") {
        count(2, 3);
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
    if (name == "dumpexceptionbacktrace") {
        exact(1);
        return action("ps_dump_exception(" + file(FileKind::Text) + ")");
    }
    if (name == "assignfile" || name == "assign") {
        exact(2);
        return action("ps_assign(" + file(FileKind::Any) + "," + as(1, b.str) + ")");
    }
    if (name == "closefile" || name == "close" || name == "flush") {
        exact(1);
        if (name == "flush") return action("ps_flush(" + file(FileKind::Text) + "," + ck + ")");
        return action("ps_close(" + file(FileKind::Any) + "," + ck + ")");
    }
    if (name == "reset" || name == "rewrite" || name == "append") {
        if (n && args[0].type->cpp == "PsBinaryFile" && name != "append") {
            count(1, 2);
            return action("ps_binary_open(" + var(0) + "," + (n == 2 ? as(1,b.i32) : "128")
                + "," + flag(name == "rewrite") + "," + ck + ")");
        }
        exact(1);
        String mode = name == "reset" ? "rb" : name == "rewrite" ? "wb" : "ab";
        return action("ps_open(" + file(FileKind::Text) + ",\"" + mode + "\"," + ck + ")");
    }
    if (name == "filepos" || name == "filesize") {
        exact(1);
        return result(b.i64, "ps_records(" + file(FileKind::Binary) + "," + flag(name == "filesize") + "," + ck + ")");
    }
    if (name == "seek") {
        exact(2);
        return action("ps_seek(" + file(FileKind::Binary) + "," + as(1,b.i64) + "," + ck + ")");
    }
    if (name == "blockread" || name == "blockwrite") {
        count(3, 4);
        bool writing = name == "blockwrite";
        String buf = writing ? address(args[1]) : "&(" + var(1) + ")";
        String call = "ps_block(" + file(FileKind::Binary) + "," + buf + "," + as(2,b.i64)
            + "," + flag(writing) + "," + flag(n == 3) + "," + ck + ")";
        if (n == 4) {
            if (args[3].type->kind != Kind::Int) error(site(3), "'" + name + "' requires an integer result variable");
            call = "(" + var(3) + "=" + call + ")";
        }
        return action(call);
    }
    if (name == "assert") {
        count(1, 2);
        if (t->kind == Kind::Proc) a = call(std::move(a), {});
        if (a.type->kind != Kind::Bool) error(site(0), "Assert requires a Boolean condition");
        String msg = n == 2 ? as(1, b.str) : "PsStr(\"Assertion failed\")";
        if (!mode.assertions) return action("((void)0)");
        return action("((" + x + ") ? (void)0 : ps_assertion_failed(" + msg + "))");
    }
    if (name == "assigned") {
        exact(1);
        if (a.is_type || !(t->pointer() || t->kind == Kind::Proc || t->kind == Kind::Interface || t->kind == Kind::Dynamic))
            error(*(a.origin ? a.origin : pos), "Assigned requires a pointer, object, procedure or dynamic array");
        if (a.numeric_address) return ordinal_value(b.boolean, a.value != 0, false);
        Expr e = pure(b.boolean, t->kind == Kind::Dynamic ? "((" + x + ").raw()!=nullptr)" : "((" + x + ")!=nullptr)");
        e.static_value = a.is_constant();
        return e;
    }
    if (name == "sizeof") {
        exact(1);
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
    if (name == "ismanagedtype") {
        exact(1);
        return ordinal_value(b.boolean, intr::holds_references(t), false);
    }
    if (name == "gettypekind") {
        exact(1);
        return ordinal_value(c.system.local("ttypekind")->type, intr::type_kind(t), false);
    }
    if (name == "typeinfo") {
        exact(1);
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
    if (name == "default") {
        exact(1);
        if (!a.is_type) error(site(0), "Default requires a type");
        UnorderedSet<Type*> visited;
        if (intr::file_type(t) || t->kind == Kind::Helper ||
            (t->kind == Kind::Record && !mode.delphi && !intr::default_field(t, visited)))
            error(site(0), "Default does not support '" + display_type(t) + "'");
        if (t->ordinal()) return ordinal_value(t, 0, false);
        if (t->real()) return convert(intr::real_constant(b.extended, x87_from_u64(0, false)), t);
        bool pointer = t->pointer() || (t->kind == Kind::Proc && t->plain_code());
        Expr e(t, pointer ? "((" + t->cpp + ")nullptr)" : t->cpp + "{}");
        e.literal = e.typed_text = t->str();
        e.static_value = pointer || t->kind == Kind::Set || t->kind == Kind::Dynamic || t->kind == Kind::Interface;
        e.numeric_address = pointer || t->kind == Kind::Dynamic || t->kind == Kind::Interface;
        if (constant_context && t->kind == Kind::Set) e.text.assign(32, 0);
        return e;
    }
    if (name == "length" || name == "low" || name == "high") {
        exact(1);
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
    if (name == "slice") {
        exact(2);
        if (!t->array()) error(site(0), "Slice requires an array and an element count");
        Type* view = c.array(Kind::Open, t->base);
        if (args[1].type->kind == Kind::Proc) args[1] = convert(std::move(args[1]), b.i64);
        Expr slice = pure(view, "ps_slice(" + view->cpp + "(" + x + ")," + integer(1) + ","
            + flag(mode.range_check) + ")");
        slice.writable_view = a.writable() || a.writable_view;
        slice.slice = true;
        slice.origin = at;
        slice.items = std::move(args);
        return slice;
    }
    if (name.starts_with("bsf") || name.starts_with("bsr")) {
        exact(1);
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
        return pure(output, "((" + output->cpp + ")ps_bit_scan(" + value.code + "," + flag(reverse) + "))");
    }
    if (name == "sarshortint" || name == "sarsmallint" || name == "sarlongint" || name == "sarint64") {
        count(1, 2);
        Type* target = name == "sarshortint" ? b.i8 : name == "sarsmallint" ? b.i16 : name == "sarlongint" ? b.i32 : b.i64;
        int mask = 8 * target->bytes - 1;
        Expr v = convert(a, target);
        String shift = n == 1 ? "1" : integer(1);
        if (v.constant && (n == 1 || args[1].constant))
            return ordinal_value(target, v.value >> (n == 1 ? 1 : args[1].value & mask), false);
        if (n == 2) shift = "((" + shift + ")&" + std::to_string(mask) + ")";
        return pure(target, "((" + target->cpp + ")((" + v.code + ")>>" + shift + "))");
    }
    if (name == "inc" || name == "dec") {
        count(1, 2);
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
    if (name == "ord" || name == "chr" || name == "succ" || name == "pred" || name == "odd" || name == "upcase") {
        exact(1);
        if (a.literal && t->str() && (name == "ord" || name == "succ" || name == "pred")) {
            a = convert(a, b.wch);
            t = b.wch;
        }
        if (name == "odd") {
            if (a.is_type || t->kind != Kind::Int) error(*(a.origin ? a.origin : pos), "Odd requires an integer");
            if (a.constant) return ordinal_value(b.boolean, a.value & 1, false);
            return pure(b.boolean, "((" + x + ")&1)");
        }
        if (name == "upcase") {
            if (t->str()) {
                if (t->wide) return pure(b.wide, "ps_wide_upper(" + x + ")");
                return pure(b.str, "ps_upper_case(" + as(0, b.str) + ")");
            }
            if (t->kind != Kind::Char) error(site(0), "UpCase requires a character or string");
            return pure(t, t->wide ? "ps_wide_case(" + x + ",true)" : "ps_upcase(" + x + ")");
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
    if (name == "ntole" || name == "leton") {
        exact(1);
        if (t->kind != Kind::Int) error(site(0), "expected an integer value");
        // All current targets are little-endian. Preserve the conversion
        // as an rvalue, including when assigned back to its input.
        if (a.constant) return a;
        return pure(t, "((" + t->cpp + ")(" + x + "))");
    }
    auto numeric = [&]() {
        exact(1);
        if (a.is_type || !(t->real() || t->kind == Kind::Int))
            error(*(a.origin ? a.origin : pos), "expected a numeric value for '" + name + "'");
    };
    if (name == "abs" || name == "sqr") {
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
    if (name == "round" || name == "trunc") {
        numeric();
        if (a.real) if (auto folded = intr::fold_real(b, name, *a.real, pc)) return *folded;
        if (t->kind == Kind::Int) return convert(a, b.i64); // exact, unlike a Double
        return pure(b.i64, "ps_" + name + "(" + x + ")", 0x1c03);
    }
    if (name == "sin" || name == "cos" || name == "arctan" || name == "ln" || name == "exp"
        || name == "int" || name == "frac" || name == "sqrt") {
        numeric();
        Optional<X87Bits> input = a.real;
        if ((constant_context || (pc && name == "sqrt")) && a.constant) {
            bool negative = !t->uns && a.value < 0;
            input = x87_from_u64(negative ? 0 - u64(a.value) : u64(a.value), negative);
        }
        if (input) {
            if (pc && name == "sqrt" && !input->top_exponent() && (input->zero() || !(input->se & 0x8000)))
                return intr::real_constant(b.extended, intr::constant_sqrt(*input));
            if (auto folded = intr::fold_real(b, name, *input, pc)) return *folded;
            if (constant_context && name != "int" && name != "frac") {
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
    if (name == "new" || name == "dispose") {
        count(1, 2);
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
    if (name == "getmem" || name == "allocmem") {
        count(1, name == "getmem" ? 2 : 1);
        String memory = name == "getmem" ? "ps_malloc(" + integer(n - 1) + ")" : "ps_calloc(1," + integer(0) + ")";
        if (n == 1) return result(b.ptr, memory);
        if (t->kind != Kind::Pointer) error(site(0), "GetMem requires a pointer variable");
        return action("(" + var(0) + "=(" + t->cpp + ")" + memory + ")");
    }
    if (name == "freemem") {
        count(1, 2);
        return result(b.i64, "ps_free_mem(" + as(0, b.ptr) + (n == 2 ? "," + integer(1) : "") + ")");
    }
    if (name == "reallocmem") {
        exact(2);
        if (t->kind != Kind::Pointer) error(site(0), "ReAllocMem requires a pointer variable");
        return result(t, "ps_realloc(" + var(0) + "," + integer(1) + ")");
    }
    if (name == "move") {
        exact(3);
        return action("ps_move(" + address(a) + ",&(" + var(1) + ")," + integer(2) + ")");
    }
    if (name.starts_with("fill") || name.starts_with("index")) {
        exact(3);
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
    if (name.starts_with("compare")) {
        exact(3);
        String fn = name == "comparedword" ? "ps_compare_words<uint32_t>" :
                    name == "compareword" ? "ps_compare_words<uint16_t>" : "ps_compare_byte";
        return pure(b.i64, fn + "(" + address(a) + "," + address(args[1]) + "," + integer(2) + ")");
    }
    if (name.ends_with("criticalsection")) {
        exact(1);
        if (t != c.system.local("trtlcriticalsection")->type)
            error(site(0), "expected a TRTLCriticalSection variable");
        String lock = "(" + var(0) + ").";
        if (name == "initcriticalsection") return action(lock + "init()");
        if (name == "donecriticalsection") return action(lock + "done()");
        if (name == "entercriticalsection") return action(lock + "lock->lock()");
        if (name == "leavecriticalsection") return action(lock + "lock->unlock()");
        return result(b.i32, "((int)" + lock + "lock->try_lock())");
    }
    if (name == "interlockedincrement" || name == "interlockeddecrement" || name == "interlockedcompareexchange") {
        bool compare = name == "interlockedcompareexchange";
        exact(compare ? 3 : 1);
        if (t->kind != Kind::Pointer && !(t->kind == Kind::Int && t->bytes == 4))
            error(site(0), "expected a 32-bit integer or pointer variable");
        if (compare)
            return result(t, "ps_compare_exchange<" + t->cpp + ">(" + var(0) + "," + as(1, t) + "," + as(2, t) + ")");
        String fn = name == "interlockedincrement" ? "__atomic_add_fetch" : "__atomic_sub_fetch";
        return result(t, fn + "(&(" + var(0) + "),1,__ATOMIC_SEQ_CST)");
    }
    if (name == "include" || name == "exclude") {
        exact(2);
        if (t->kind != Kind::Set) error(site(0), "set variable required");
        String item = as(1, t->base);
        if (t->base->kind == Kind::Char && t->base->bytes == 1) item = "(unsigned char)(" + item + ")";
        return action("(" + var(0) + ")." + (name == "include" ? "add(" : "remove(") + item + ")");
    }
    if (name == "setlength") {
        if (n < 2 || (n > 2 && t->str())) error(*at, "invalid number of dimensions for SetLength");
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
    if (name == "setstring") {
        exact(3);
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
    if (name == "uniquestring") {
        exact(1);
        if (t->kind != Kind::String) error(site(0), "UniqueString requires a managed string variable");
        return action("ps_unique(" + var(0) + ")");
    }
    if (name == "setmultibyteconversioncodepage") {
        exact(1);
        return action("(ps_default_codepage=" + as(0, b.u16) + ")");
    }
    if (name == "setcodepage") {
        count(2, 3);
        if (t->kind != Kind::String || t->wide) error(site(0), "SetCodePage requires a byte string variable");
        return action("ps_set_code_page(" + var(0) + "," + as(1, b.u16) + ","
            + (n == 3 ? as(2, b.boolean) : "true") + ")");
    }
    if (name == "stringcodepage") {
        exact(1);
        return pure(b.u16, "ps_string_code_page(" + as(0, t->wide ? b.wide : b.str) + ")");
    }
    if (name == "copy") {
        count(1, 3);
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
    if (name == "delete") {
        exact(3);
        if (!t->str() && t->kind != Kind::Dynamic) error(site(0), "Delete requires a string or dynamic array");
        return action("ps_delete(" + var(0) + "," + integer(1) + "," + integer(2) + ")");
    }
    if (name == "insert") {
        exact(3);
        Type* dst = args[1].type;
        if (!dst->str() && dst->kind != Kind::Dynamic) error(site(1), "Insert requires a string or dynamic array");
        Type* elem = dst->kind == Kind::Dynamic ? dst->base : dst->wide ? b.wide : b.str;
        return action("ps_insert(" + as(0, elem) + "," + var(1) + "," + integer(2) + ")");
    }
    if (name == "pos" || name == "concat") {
        if (name == "pos") count(2, 3);
        else if (auto array = std::ranges::find_if(args, [](const Expr& e) { return e.type->kind == Kind::Dynamic; });
                 array != args.end()) {
            Type* type = array->type;
            // Read the operands from left to right, before joining any.
            String prefix, code;
            bool sequence = std::ranges::any_of(args, [](const Expr& e) { return e.effect; });
            for (usize i = 0; i < n; ++i) {
                Expr part = convert(args[i], type);
                String value = sequence ? capture(prefix, part, type, part.code) : part.code;
                code = i ? "ps_concat(" + code + "," + value + ")" : value;
            }
            return pure(type, prefix.empty() ? code : sequenced(prefix, code));
        }
        Type* s = b.str;
        for (const Expr& part : args)
            if (part.type->wide || part.type == b.pwide) s = b.wide;
        String code = as(0, s);
        if (name == "pos")
            return pure(b.i64, "ps_pos(" + code + "," + as(1, s) + (n > 2 ? "," + integer(2) : "") + ")");
        // Two operands are only read by the join. From three on, each keeps
        // the value it had before the next one was evaluated.
        if (n == 1) return pure(s, code);
        if (n == 2) return pure(s, "ps_concat(" + code + "," + as(1, s) + ")");
        Expr sum = convert(args[0], s);
        for (usize i = 1; i < n; ++i) sum = concatenate(std::move(sum), args[i], s);
        return sum;
    }
    if (name == "stringofchar") {
        exact(2);
        Type* ch = t->wide || (a.literal && t->str()) ? b.wch : b.ch;
        return pure(ch->wide ? b.wide : b.str, "ps_repeat((" + ch->cpp + ")(" + as(0, ch)
            + ")," + integer(1) + ")");
    }
    if (name == "strlen" || name == "widechartostring") {
        exact(1);
        bool wide = name == "widechartostring" || t->wide ||
            ((t->kind == Kind::Pointer || t->kind == Kind::Array) && t->base && t->base->kind == Kind::Char && t->base->wide);
        // A full fixed array or ShortString need not be NUL terminated.
        String chars = t->kind == Kind::Array || t->kind == Kind::ShortString ||
                (t->kind == Kind::Pointer && t->base->kind == Kind::Char && t->base->wide != wide)
            ? "(" + as(0, wide ? b.wide : b.str) + ").data()" : as(0, wide ? b.pwide : b.pchar);
        if (name == "strlen") return pure(b.i64, "ps_strlen(" + chars + ")");
        return pure(b.str, "PsStr(PsWide(" + chars + "))");
    }
    if (name == "utf8encode" || name == "utf8decode") {
        exact(1);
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
    fail("unknown intrinsic '" + name + "'");
}

} // namespace Ftl::Pascal
