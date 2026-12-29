// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

bool is_intrinsic(StringView name) {
    static const UnorderedSet<StringView> names = {
        "read", "readln", "write", "writeln", "str", "val", "assign", "assignfile", "reset", "rewrite", "append",
        "close", "closefile", "eof", "eoln", "flush", "ioresult", "halt", "paramstr", "paramcount",
        "blockread", "blockwrite", "filepos", "filesize", "seek",
        "exceptobject", "exceptaddr", "exceptframes", "exceptframecount", "dumpexceptionbacktrace",
        "assert", "assigned", "sizeof", "typeinfo", "default", "low", "high",
        "inc", "dec", "ord", "chr", "succ", "pred", "odd", "abs", "sqr", "round", "trunc", "sqrt",
        "sarshortint", "sarsmallint", "sarlongint", "sarint64", "slice",
        "bsfbyte", "bsfword", "bsfdword", "bsfqword", "bsrbyte", "bsrword", "bsrdword", "bsrqword",
        "sin", "cos", "arctan", "ln", "exp", "pi", "int", "frac", "random", "randomize",
        "getmem", "allocmem", "freemem", "reallocmem", "move", "fillchar", "filldword", "comparemem", "comparebyte", "new", "dispose",
        "initcriticalsection", "donecriticalsection", "entercriticalsection", "leavecriticalsection",
        "tryentercriticalsection", "interlockedincrement", "interlockeddecrement", "interlockedcompareexchange",
        "length", "setlength", "copy", "delete", "insert", "pos", "setstring", "uniquestring", "concat",
        "include", "exclude", "stringofchar", "upcase", "strlen", "strcomp", "ansistrcomp",
        "utf8encode", "utf8decode", "widechartostring", "ntole", "leton", "getfpcheapstatus",
        "getcurrentthreadid", "getprocessid", "setcodepage", "stringcodepage", "setmultibyteconversioncodepage"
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

static Optional<Expr> fold_real(Builtins& b, const String& name, X87Bits v) {
    if (name == "abs") {
        v.se &= 0x7fff;
        return real_constant(b.extended, v);
    }
    if (name == "sqr") {
        X87Bits squared;
        if (x87_fold('*', v, v, &squared)) return real_constant(b.extended, squared);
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

static String flag(bool b) { return b ? "true" : "false"; }

// Ordinals in TypInfo.TTypeKind, including the Unix WideString ABI.
static int type_kind(Type* t) {
    switch (t->kind) {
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
        case Kind::Interface: return 14;
        case Kind::Class: return 15;
        case Kind::Bool: return 18;
        case Kind::Dynamic: return 21;
        case Kind::ClassRef: return 28;
        case Kind::Pointer: return 29;
        case Kind::Opaque: return t->cpp == "PsFile" || t->cpp == "PsBinaryFile" ? 27 : 13;
        default: return 0;
    }
}

static String type_name(Type* t) {
    if (t->at) return t->at->spelling();
    if (t->name == "integer") return "LongInt";
    if (t->name == "cardinal") return "LongWord";
    if (t->name == "string") return "AnsiString";
    for (auto name : {"ShortInt","Byte","SmallInt","Word","Int64","QWord","Boolean","ByteBool","WordBool",
                      "LongBool","Char","WideChar","Single","Double","WideString","ShortString","Pointer",
                      "PChar","PWideChar","TVarRec","TRTLCriticalSection","Text"})
        if (fold(name) == t->name) return name;
    return t->name;
}

static String enum_names(Type* t) {
    String names = "{";
    for (auto* v : t->fields)
        names += "{" + std::to_string(v->value.value) + "," + quoted(v->at->spelling()) + "},";
    return names + "}";
}

static String format(Parser& p, const Expr& e, const String& width) {
    Type* t = e.type;
    if (!e.precision.empty() && !t->real()) p.fail("only a real value accepts a precision");
    if (t->real())
        return "ps_fmt_real(" + e.code + "," + flag(t->bytes == 4) + "," + width + ","
            + (e.precision.empty() ? "-1" : e.precision) + ")";
    if (t->kind == Kind::Bool) return "PsStr((" + e.code + ")?\"TRUE\":\"FALSE\")";
    if (t->kind == Kind::Enum)
        return "ps_fmt_enum(" + e.code + "," + width + "," + enum_names(t) + ")";
    if (t->kind == Kind::Int)
        return String(t->uns ? "ps_fmt_uint(" : "ps_fmt_int(") + e.code + ")";
    if (t->kind == Kind::Char) {
        if (t->wide) return "PsStr(PsWide((char16_t)(" + e.code + ")))";
        return "PsStr((char)(" + e.code + "))";
    }
    if (t->str()) return "PsStr(" + e.code + ")";
    if ((t->kind == Kind::Pointer || t->kind == Kind::Array) && t->base && t->base->kind == Kind::Char)
        return t->base->wide ? "PsStr(PsWide(" + e.code + "))" : "PsStr(" + e.code + ")";
    p.fail("cannot write value of type '" + t->name + "'");
}

static String io(Parser& p, const String& name, const Vec<Expr>& args) {
    bool write = name.starts_with("write");
    String ck = flag(p.pos->mode.io_check);
    String file = write ? "ps_output" : "ps_input";
    String code = "([&](){";
    usize i = 0;
    if (!args.empty() && args[0].type->cpp == "PsFile") {
        file = p.fresh("pf");
        code += "auto& " + file + "=(" + args[0].code + ");";
        ++i;
    }
    for (; i < args.size(); ++i) {
        const Expr& e = args[i];
        Type* t = e.type;
        if (write) {
            String width = "-1";
            if (!e.width.empty()) {
                width = p.fresh("pw");
                code += "int " + width + "=(" + e.width + ");";
            }
            code += "ps_write(" + file + "," + format(p, e, width) + "," + width + "," + ck + ");";
        } else {
            if (!e.writable()) p.fail("read requires a variable");
            if (t->str() || t == p.b.ch)
                code += "ps_read(" + file + "," + e.target() + "," + ck + ");";
            else if (t->real() || t->kind == Kind::Int)
                code += "ps_read_number(" + file + "," + e.target() + "," + flag(t->real())
                    + "," + flag(t->uns) + "," + ck + ");";
            else p.fail("cannot read value of type '" + t->name + "'");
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
    auto count = [&](usize lo, usize hi) {
        if (n < lo || n > hi) fail("wrong number of arguments for '" + name + "'");
    };
    auto exact = [&](usize k) { count(k, k); };
    auto var = [&](usize i) {
        if (!args[i].writable() || (args[i].sym && args[i].sym->role == Role::Const
                && !args[i].sym->typed_const)) fail("'" + name + "' requires a variable");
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
    enum class FileKind { Text, Binary, Any };
    auto file = [&](FileKind kind) {
        const String& cpp = args[0].type->cpp;
        if (kind == FileKind::Text && cpp != "PsFile") fail("'" + name + "' requires a text file variable");
        if (kind == FileKind::Binary && cpp != "PsBinaryFile") fail("'" + name + "' requires a binary file variable");
        if (cpp != "PsFile" && cpp != "PsBinaryFile") fail("'" + name + "' requires a file variable");
        return var(0);
    };
    auto address = [](const Expr& e) {
        if (e.lvalue) return "&(" + e.code + ")";
        if (e.literal && e.type->str()) return "(" + e.code + ").data()";
        return "ps_const_address(" + e.code + ")";
    };
    String ck = flag(pos->mode.io_check);
    const Mode& mode = (at ? at : pos)->mode;
    bool pc = mode.pc24;
    if (name == "write" || name == "writeln" || name == "read" || name == "readln")
        return action(intr::io(*this, name, args));
    if (name == "halt") { count(0, 1); return action("exit(" + (n ? args[0].code : "ps_exitcode") + ")"); }
    if (name == "ioresult") { exact(0); return result(b.i32, "ps_ioresult()"); }
    if (name == "eof" || name == "eoln") {
        count(0, 1);
        String input = n ? file(name == "eoln" ? FileKind::Text : FileKind::Any) : "ps_input";
        return result(b.boolean, "ps_eof(" + input + "," + flag(name == "eoln") + "," + ck + ")");
    }
    if (name == "paramcount") { exact(0); return Expr(b.i32, "(ps_argc-1)"); }
    if (name == "getcurrentthreadid") { exact(0); return Expr(b.u64, "((uintptr_t)pthread_self())"); }
    if (name == "getprocessid") { exact(0); return Expr(b.i32, "getpid()"); }
    if (name == "getfpcheapstatus") {
        exact(0);
        c.heap_stats = true;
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
        return result(n ? b.i32 : b.extended, n ? "ps_random(" + args[0].code + ")" : "ps_random()");
    }

    if (!n) fail("missing argument to '" + name + "'");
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
    if (name == "paramstr") { exact(1); return result(b.str, "ps_param(" + x + ")"); }
    if (name == "str") {
        exact(2);
        if (!args[1].type->str()) fail("Str requires a string destination");
        String width = a.width.empty() ? "-1" : a.width;
        String text = intr::format(*this, a, "ps_width");
        return action("([&](){int ps_width=(" + width + ");" + var(1) + "=" + args[1].type->cpp
            + "(ps_pad(" + text + ",ps_width));}())");
    }
    if (name == "val") {
        exact(3);
        Type* dst = args[1].type;
        if (dst->kind == Kind::Enum && args[2].type->kind == Kind::Int)
            return action("(" + var(2) + "=ps_val_enum(" + as(0, b.str) + "," + var(1) + ","
                + intr::enum_names(dst) + "))");
        if ((!dst->real() && dst->kind != Kind::Int) || args[2].type->kind != Kind::Int)
            fail("Val requires a numeric destination and an integer error position");
        String fn = dst->real() ? "ps_val_real" : "ps_val_integer";
        return action("(" + var(2) + "=" + fn + "(" + as(0, b.str) + "," + var(1) + "))");
    }
    if (name == "dumpexceptionbacktrace") {
        exact(1);
        return action("ps_dump_exception(" + var(0) + ")");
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
            if (args[3].type->kind != Kind::Int) fail("'" + name + "' requires an integer result variable");
            call = "(" + var(3) + "=" + call + ")";
        }
        return action(call);
    }
    if (name == "assert") {
        count(1, 2);
        if (!pos->mode.assertions) return action("((void)0)");
        String msg = n == 2 ? as(1, b.str) : "PsStr(\"Assertion failed\")";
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
    if (name == "typeinfo") {
        exact(1);
        if (t == b.extended) t = b.dbl;
        int kind = intr::type_kind(t);
        if (!kind) fail("no type information available");
        usize id = 0;
        while (id < c.types.size() && c.types[id].get() != t) ++id;
        String metadata = "ps_typeinfo<" + std::to_string(id) + ">(" + std::to_string(kind) + "," +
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
        if (!a.is_type) fail("Default requires a type");
        if (t->ordinal()) return ordinal_value(t, 0, false);
        if (t->real()) return convert(intr::real_constant(b.extended, x87_from_u64(0, false)), t);
        bool pointer = t->pointer() || (t->kind == Kind::Proc && !t->of_object);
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
        if (t->kind == Kind::Array) {
            if (length) return ordinal_value(b.i64, t->high - t->low + 1, false);
            Type* index = t->index && t->index->kind != Kind::Int ? t->index : b.i64;
            return ordinal_value(index, low ? t->low : t->high, false);
        }
        if (t->kind == Kind::ShortString && !length) return ordinal_value(b.i64, low ? 0 : t->high, false);
        if (length && t->kind == Kind::Char) return ordinal_value(b.i64, 1, false);
        if (a.literal && t->str()) {
            i64 size = t->wide || !a.typed_text ? utf16_literal(a.text).size() : a.text.size();
            return ordinal_value(b.i64, low ? 1 : size, false);
        }
        if (t->ordinal() && !length) return ordinal_value(t, low ? t->low : t->high, false);
        if (t->str() || t->array()) {
            if (low) return ordinal_value(b.i64, t->str() ? 1 : 0, false);
            if (a.is_type) fail("runtime bound requires a value");
            auto e = pure(b.i64, "((" + x + ").size()" + (!length && t->array() ? "-1" : "") + ")");
            e.demand.score |= t->array() ? 0x1c47 : 0x1c43;
            e.demand.bound = true;
            e.demand.string_length = e.demand.calllike = t->str();
            return e;
        }
        if (length && !a.is_type && t->kind == Kind::Pointer && t->base && t->base->kind == Kind::Char)
            return pure(b.i64, "ps_strlen(" + x + ")");
        fail("invalid argument for '" + name + "'");
    }
    if (name == "slice") {
        exact(2);
        if (!t->array() || !args[1].type->ordinal()) fail("Slice requires an array and an element count");
        Type* view = c.array(Kind::Open, t->base);
        Expr slice = pure(view, "ps_slice(" + view->cpp + "(" + x + ")," + args[1].code + ","
            + flag(pos->mode.range_check) + ")");
        slice.writable_view = a.writable() || a.writable_view;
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
        if (v.constant && (n == 1 || args[1].constant))
            return ordinal_value(target, v.value >> (n == 1 ? 1 : args[1].value & mask), false);
        String shift = n == 1 ? "1" : "((" + args[1].code + ")&" + std::to_string(mask) + ")";
        return pure(target, "((" + target->cpp + ")((" + v.code + ")>>" + shift + "))");
    }
    if (name == "inc" || name == "dec") {
        count(1, 2);
        String delta = n == 2 ? args[1].code : "1";
        String op = name == "inc" ? "+=" : "-=";
        String dst = var(0);
        if (t == b.ptr) dst = "((char*&)" + dst + ")";
        else if (t->kind != Kind::Pointer && !t->ordinal()) fail("expected ordinal or pointer variable");
        if (t->ordinal() && t->bytes < 8 && pos->mode.range_check) {
            String change = name == "inc" ? "ps_ordinal(" : "-ps_ordinal(";
            return action("ps_step(" + dst + "," + change + delta + ")," + std::to_string(t->low) + ","
                + std::to_string(t->high) + ")");
        }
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
            if (t->kind != Kind::Char) fail("UpCase requires a character or string");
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
            n += step;
            for (int bytes = 1; bytes <= 8; bytes *= 2) {
                __int128 sign = __int128(1) << (bytes * 8 - 1);
                if (-sign <= n && n < sign) return ordinal_value(c.integer(bytes, false), i64(n));
                if (0 <= n && n < 2 * sign) return ordinal_value(c.integer(bytes, true), i64(n));
            }
            error(*(a.origin ? a.origin : pos), "integer overflow in constant expression");
        }
        if (step && a.constant && t->kind != Kind::Int && (step > 0 ? a.value >= t->high : a.value <= t->low))
            error(*(a.origin ? a.origin : pos), "constant outside range of '" + display_type(t) + "'");
        if (step && t->ordinal() && t->bytes < 8 && pos->mode.range_check && !a.constant)
            return pure(to, "ps_checked_cast<" + to->cpp + ">(ps_ordinal(" + x + ")" + (step == 1 ? "+1," : "-1,")
                + std::to_string(t->low) + "," + std::to_string(t->high) + ")");
        if (a.constant) return ordinal_value(to, i64(u64(a.value) + u64(step)), false);
        String v = t == b.ch ? "((unsigned char)(" + x + "))" : "(" + x + ")";
        return pure(to, "((" + to->cpp + ")(" + v + (step ? step == 1 ? "+1" : "-1" : "") + "))");
    }
    if (name == "ntole" || name == "leton") {
        exact(1);
        if (!t->ordinal()) fail("expected an integer value");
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
        if (a.real) if (auto folded = intr::fold_real(b, name, *a.real)) return *folded;
        Type* r = t->ordinal() && t->bytes < 4 ? b.i32 : t == b.u32 && !pos->mode.integer32 ? b.i64 : t;
        if (a.constant) {
            u64 v = u64(a.value);
            if (name == "sqr") v *= v;
            else if (!t->uns && a.value < 0) v = 0 - v;
            return ordinal_value(r, i64(v), false);
        }
        if (pc && name == "sqr" && t->real())
            return pure(r, (mode.compact ? "ps_pc_shared_sqr((" : "ps_pc_sqr((") + x + "))", 1);
        String fn = name == "abs" ? "ps_abs" : "ps_sqr";
        return pure(r, fn + "((" + r->cpp + ")(" + x + "))", name == "abs" && !t->real() ? 0xcc0 : 1);
    }
    if (name == "round" || name == "trunc") {
        numeric();
        if (a.real) if (auto folded = intr::fold_real(b, name, *a.real)) return *folded;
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
            if (auto folded = intr::fold_real(b, name, *input)) return *folded;
            if (constant_context && name != "int" && name != "frac") {
                double v = x87_to_f64(*input);
                double value = name == "sin" ? std::sin(v) : name == "cos" ? std::cos(v) :
                               name == "arctan" ? std::atan(v) : name == "ln" ? std::log(v) :
                               name == "exp" ? std::exp(v) : std::sqrt(v);
                return intr::real_constant(b.extended, x87_from_double(value));
            }
        }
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
        return pure(b.extended, fn + "((double)(" + x + ")" + tail + ")", 1);
    }
    if (name == "new" || name == "dispose") {
        exact(1);
        if (name == "dispose" && t == b.ptr) return action("ps_dealloc(" + x + ")");
        if (t->kind != Kind::Pointer || !t->base || t == b.ptr) fail("typed pointer expected");
        if (name == "new") return action("(" + var(0) + "=ps_new<" + t->base->cpp + ">())");
        if (t->base->kind == Kind::Array && t->base->releases_interfaces)
            return action("ps_dispose_ordered(" + x + ")");
        return action("ps_dispose(" + x + ")");
    }
    if (name == "getmem" || name == "allocmem") {
        count(1, name == "getmem" ? 2 : 1);
        String memory = name == "getmem" ? "ps_malloc(" + args.back().code + ")" : "ps_calloc(1," + x + ")";
        if (n == 1) return result(b.ptr, memory);
        if (t->kind != Kind::Pointer) fail("GetMem requires a pointer variable");
        return action("(" + var(0) + "=(" + t->cpp + ")" + memory + ")");
    }
    if (name == "freemem") {
        count(1, 2);
        return result(b.i64, "ps_free_mem(" + x + (n == 2 ? "," + args[1].code : "") + ")");
    }
    if (name == "reallocmem") {
        exact(2);
        return result(t, "ps_realloc(" + var(0) + "," + args[1].code + ")");
    }
    if (name == "move" || name == "comparebyte") {
        exact(3);
        if (name == "comparebyte")
            return pure(b.i64, "ps_compare_byte(" + address(a) + "," + address(args[1]) + "," + args[2].code + ")");
        return action("ps_move(" + address(a) + ",&(" + var(1) + ")," + args[2].code + ")");
    }
    if (name == "fillchar" || name == "filldword") {
        exact(3);
        String fn = name == "fillchar" ? "ps_fill" : "ps_fill_dword";
        return action(fn + "(&(" + var(0) + ")," + args[1].code + "," + args[2].code + ")");
    }
    if (name == "comparemem") {
        exact(3);
        return pure(b.boolean, "ps_equal(" + x + "," + args[1].code + "," + args[2].code + ")");
    }
    if (name.ends_with("criticalsection")) {
        exact(1);
        String lock = "(" + var(0) + ").";
        if (name == "initcriticalsection") return action(lock + "init()");
        if (name == "donecriticalsection") return action(lock + "done()");
        if (name == "entercriticalsection") return action(lock + "lock->lock()");
        if (name == "leavecriticalsection") return action(lock + "lock->unlock()");
        return result(b.i32, "((int)" + lock + "lock->try_lock())");
    }
    if (name == "interlockedincrement" || name == "interlockeddecrement") {
        exact(1);
        String fn = name == "interlockedincrement" ? "__atomic_add_fetch" : "__atomic_sub_fetch";
        return result(t, fn + "(&(" + var(0) + "),1,__ATOMIC_SEQ_CST)");
    }
    if (name == "interlockedcompareexchange") {
        exact(3);
        if (t->kind != Kind::Int && t->kind != Kind::Pointer) fail("integer or pointer variable expected");
        return result(t, "ps_compare_exchange<" + t->cpp + ">(" + var(0) + "," + as(1, t) + "," + as(2, t) + ")");
    }
    if (name == "include" || name == "exclude") {
        exact(2);
        if (t->kind != Kind::Set) fail("set variable required");
        return action("(" + var(0) + ")." + (name == "include" ? "add(" : "remove(") + args[1].code + ")");
    }
    if (name == "setlength") {
        if (n < 2 || (n > 2 && t->str())) fail("invalid number of dimensions for SetLength");
        if (!t->str() && t->kind != Kind::Dynamic) fail("SetLength requires a string or dynamic array");
        String dims;
        Type* d = t;
        for (usize i = 1; i < n; ++i) {
            if (i > 1 && (!d || d->kind != Kind::Dynamic)) fail("too many dimensions for SetLength");
            d = d->base;
            if (i != 1) dims += ",";
            dims += args[i].code;
        }
        return action("(" + var(0) + ").resize(" + dims + ")");
    }
    if (name == "setstring") {
        exact(3);
        if (!t->str()) fail("SetString requires a string variable");
        Type* src = args[1].type;
        String ptr = args[1].code;
        if (src->str() || src->kind == Kind::Char) {
            src = src->wide ? b.pwide : b.pchar;
            ptr = as(1, src);
        }
        if (src->kind == Kind::Array) ptr = "(" + ptr + ").data()";
        if ((src->kind == Kind::Pointer || src->kind == Kind::Array) &&
            src->base->kind == Kind::Char && src->base->wide != t->wide) {
            // Count is in source characters. Decode only those bytes/units,
            // including any embedded NULs, before converting to the target.
            return action("ps_set_transcoded(" + var(0) + "," + ptr + "," + args[2].code + ")");
        }
        return action("ps_setstring(" + var(0) + "," + ptr + "," + args[2].code + ")");
    }
    if (name == "uniquestring") {
        exact(1);
        return action("ps_unique(" + var(0) + ")");
    }
    if (name == "setmultibyteconversioncodepage") {
        exact(1);
        return action("(ps_default_codepage=" + as(0, b.u16) + ")");
    }
    if (name == "setcodepage") {
        count(2, 3);
        if (t->kind != Kind::String || t->wide) fail("SetCodePage requires a byte string variable");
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
        String start = n > 1 ? args[1].code : t->array() ? "0" : "1";
        return pure(ret, "ps_copy(" + source + "," + start + (n > 2 ? "," + args[2].code : "") + ")");
    }
    if (name == "delete") {
        exact(3);
        return action("ps_delete(" + var(0) + "," + args[1].code + "," + args[2].code + ")");
    }
    if (name == "insert") {
        exact(3);
        Type* dst = args[1].type;
        Type* elem = dst->kind == Kind::Dynamic ? dst->base : dst->wide ? b.wide : b.str;
        return action("ps_insert(" + as(0, elem) + "," + var(1) + "," + args[2].code + ")");
    }
    if (name == "pos" || name == "concat") {
        if (name == "pos") count(2, 3);
        Type* s = b.str;
        for (const Expr& part : args)
            if (part.type->wide || part.type == b.pwide) s = b.wide;
        String code = as(0, s);
        if (name == "pos")
            return pure(b.i64, "ps_pos(" + code + "," + as(1, s) + (n > 2 ? "," + args[2].code : "") + ")");
        for (usize i = 1; i < n; ++i) code = "ps_concat(" + code + "," + as(i, s) + ")";
        return pure(s, code);
    }
    if (name == "stringofchar") {
        exact(2);
        Type* ch = t->wide || (a.literal && t->str()) ? b.wch : b.ch;
        return pure(ch->wide ? b.wide : b.str, "ps_repeat((" + ch->cpp + ")(" + as(0, ch)
            + ")," + args[1].code + ")");
    }
    if (name == "strlen" || name == "strcomp" || name == "ansistrcomp" || name == "widechartostring") {
        bool compare = name.ends_with("strcomp");
        exact(compare ? 2 : 1);
        bool wide = name == "widechartostring";
        for (const auto& arg : args) {
            Type* ty = arg.type;
            wide |= ty->wide || ((ty->kind == Kind::Pointer || ty->kind == Kind::Array)
                && ty->base && ty->base->kind == Kind::Char && ty->base->wide);
        }
        auto chars = [&](usize i) {
            // A full fixed array or ShortString need not be NUL terminated.
            Type* ty = args[i].type;
            if (ty->kind == Kind::Array || ty->kind == Kind::ShortString ||
                (ty->kind == Kind::Pointer && ty->base->kind == Kind::Char && ty->base->wide != wide))
                return "(" + as(i, wide ? b.wide : b.str) + ").data()";
            return as(i, wide ? b.pwide : b.pchar);
        };
        if (compare)
            return pure(b.i32, "ps_strcomp(" + chars(0) + "," + chars(1) + "," + flag(name == "ansistrcomp") + ")");
        if (name == "strlen") return pure(b.i64, "ps_strlen(" + chars(0) + ")");
        return pure(b.str, "PsStr(PsWide(" + chars(0) + "))");
    }
    if (name == "utf8encode" || name == "utf8decode") {
        exact(1);
        return convert(a, name == "utf8encode" ? b.str : b.wide);
    }
    fail("unknown intrinsic '" + name + "'");
}

} // namespace Ftl::Pascal
