// MIT License, see LICENSE
#include "pascal/model.h"
#include "pascal/variants.h"
#include "front/lexer.h"

namespace Ftl::Pascal {

bool compatible_elements(Type* a, Type* b, bool structural_arrays) {
    // RawByteString accepts any byte-string code page in arrays. Scalar
    // var parameters still require an exact string type.
    return same_storage(a, b, structural_arrays) || renamed(a, b) ||
           (a->byte_string() && b->byte_string() && (a->code_page == cp_none || b->code_page == cp_none));
}

bool same_storage(Type* a, Type* b, bool structural_arrays) {
    if (a == b) return true;
    if (a->kind != b->kind) return false;
    if (a->kind == Kind::Proc)
        return a->of_object == b->of_object && a->nested == b->nested && a->reference == b->reference && procedure_abi(a->convention) == procedure_abi(b->convention) &&
               matching(a->params, b->params) && same_storage(a->result, b->result);
    if (a->kind == Kind::Pointer || a->kind == Kind::ClassRef ||
        a->kind == Kind::BinaryFile || a->kind == Kind::Open) return a->base == b->base;
    if (a->kind == Kind::Array) {
        // Only FPC and ObjFPC assignments and arguments compare fixed arrays by shape.
        if (!structural_arrays || a->low != b->low || a->high != b->high || a->cpp != b->cpp) return false;
        if (a->index != b->index && (!a->index || !b->index || !compatible_ordinal(a->index, b->index))) return false;
    }
    if (a->kind == Kind::Array || a->kind == Kind::Dynamic)
        return compatible_elements(a->base, b->base, structural_arrays);
    if (a->kind == Kind::Set)
        return a->low == b->low && a->high == b->high && a->cpp == b->cpp && compatible_ordinal(a->base, b->base);
    if (a->kind == Kind::ShortString) return a->bytes == b->bytes;
    if (a->kind == Kind::Float) return a->cpp == b->cpp && !a->at && !b->at;
    return false;
}

Vec<u16> utf16_literal(StringView s) {
    Vec<u16> units;
    for (const char *p = s.data(), *end = p + s.size(); p != end;) {
        u32 ch = decode_utf8(p, end);
        if (ch > 0x10ffff) ch = 0xfffd;
        if (ch > 0xffff) {
            ch -= 0x10000;
            units.push_back(u16(0xd800 + (ch >> 10)));
            ch = 0xdc00 + (ch & 1023);
        }
        units.push_back(u16(ch));
    }
    return units;
}

Routine* callback_target(const Expr& arg, Type* t, bool cast) {
    // Limit routine address lookup to the named overload group.
    const Scope* scope = arg.sym->scope;
    const Scope* api = scope->module && scope->module->impl == scope ? scope->module->exports : nullptr;
    bool multiple = false;
    Overloads choices(arg);
    // Once the method name is visible, FPC matches the signature against
    // all overloads in the declaring class, regardless of visibility.
    bool method = arg.sym->routine->owner && t->of_object;
    bool raw_address = false;
    if (arg.origin) {
        const Mode& mode = arg.origin->mode;
        if (method && mode.classic_procvars == arg.untyped_address) return nullptr;
        if (t->plain_code()) {
            if (!mode.classic_procvars && !arg.untyped_address) return nullptr;
            raw_address = arg.untyped_address && (cast || mode.classic_procvars);
            if (raw_address && !cast && !mode.pointer_to_procvar) return nullptr;
        }
    }
    if (method) choices.head = scope->local(arg.sym->name);
    while (auto* s = choices.next(method)) {
        if (!method && s->scope != scope && s->scope != api) break;
        if (s != arg.sym) multiple = true;
        Routine* r = s->routine;
        if (t->of_object != (r->owner && !r->is_static)) continue;
        if (t->of_object && arg.type_receiver && !r->class_method) continue;
        if (procedure_abi(t->convention) == procedure_abi(r->convention) &&
            matching(t->params, r->params) && same_storage(t->result, r->result)) return r;
    }
    if (t->reference) {
        // Routine references accept both methods and free routines.
        Type plain = *t;
        plain.reference = false;
        for (bool object : {true, false}) {
            plain.of_object = object;
            if (auto* r = callback_target(arg, &plain)) return r;
        }
        return nullptr;
    }
    // A raw code pointer cannot disambiguate a set of overloads.
    if (raw_address && !multiple) {
        Routine* r = arg.sym->routine;
        if (!r->owner || r->is_static) return r;
    }
    return nullptr;
}

bool character_array(const Type* t) { return t->kind == Kind::Array && t->characters(); }

bool inherits(Type* source, Type* target, u32 limit) {
    for (Type* t = source; t; t = t->base) {
        if (t == target) return true;
        if (t->completed_at > limit) return false;
        if (target->kind == Kind::Interface)
            for (auto* iface : t->interfaces)
                if (inherits(iface, target, limit)) return true;
    }
    return false;
}

// Check for an explicit interface entry on this class or an ancestor.
bool implements(Type* t, Type* iface, u32 limit) {
    for (; t && t->completed_at <= limit; t = t->base)
        if (std::ranges::contains(t->interfaces, iface)) return true;
    return false;
}

// Use static storage so PWideChar remains valid after initialization.
String wide_literal(const Vec<u16>& units) {
    static constexpr char hex[] = "0123456789abcdef";
    String code = "u\"";
    bool escaped = false;
    for (u16 ch : units) {
        // Escape hex digits after a hex escape to avoid extending it.
        bool digit = (ch >= '0' && ch <= '9') || ((ch | 32) >= 'a' && (ch | 32) <= 'f');
        if (ch >= ' ' && ch < 127 && ch != '"' && ch != '\\' && ch != '?' && !(escaped && digit)) {
            code += char(ch);
            escaped = false;
            continue;
        }
        escaped = true;
        code += "\\x";
        for (int sh = 12; sh >= 0; sh -= 4) code += hex[(ch >> sh) & 15];
    }
    return code + "\"";
}

namespace convert_impl {

// Scale by 10000 and round decimal ties away from zero, allowing for
// binary approximation just below the midpoint.
static i64 currency_literal(X87Bits v) {
    int down = 16383 + 63 - (v.se & 0x7FFF);
    if (down <= 0) return INT64_MAX;
    if (down > 100) return 0;
    unsigned __int128 half = (unsigned __int128)1 << (down - 1), error = down > 30 ? 5000 : 0;
    unsigned __int128 n = ((unsigned __int128)v.m * 10000 + half + error) >> down;
    i64 units = n > u64(INT64_MAX) ? INT64_MAX : i64(n);
    return v.se & 0x8000 ? -units : units;
}

// Round binary80 directly to Single. Rounding through Double can
// introduce a false tie at a Single midpoint.
static float single_constant(X87Bits v) {
    if (v.top_exponent()) return float(x87_to_f64(v));
    int exp = max(1, v.se & 0x7fff) - 16383;
    SfBits mag = sf_round(false, v.m, 0, exp - 127, false, {24, 127});
    return std::bit_cast<float>(u32(mag.lo) | (u32(v.se >> 15) << 31));
}

static bool pointer_assignment(Type* source, Type* target, u32 limit) {
    if (source->kind != target->kind) return false;
    if (target->kind == Kind::Class) return inherits(source, target, limit);
    if (target->kind == Kind::ClassRef) return inherits(source->base, target->base, limit);
    if (object_upcast(source, target)) return true;
    return same_storage(source, target);
}

static bool character_pointer(Type* t) {
    return t->kind == Kind::Pointer && t->base->kind == Kind::Char;
}

// The wide form of a narrow string made of ASCII literals and integers.
static Code widened(Compiler& c, Code x) {
    if (x->op == Op::Literal) {
        auto text = c.plain_text.find(cpp::leaf(x));
        return text == c.plain_text.end() ? nullptr : c.literal(utf16_literal(text->second));
    }
    if (x->op == Op::Call) {
        StringView name = cpp::leaf((*x)[0]);
        if (name == "ps_int_to_str") return cpp::compute("ps_int_to_wide", {(*x)[1]});
        if (name == "ps_uint_to_str") return cpp::compute("ps_uint_to_wide", {(*x)[1]});
        return nullptr;
    }
    if (x->op != Op::Join || x->detail & Node::Wide) return nullptr;
    Code parts[2];
    for (usize i = 0; i < 2; ++i) {
        Code slot = (*x)[i], value = widened(c, (*slot)[0]);
        if (!value) return nullptr;
        parts[i] = cpp::slot(value, slot->slot_flags, slot->text);
    }
    return cpp::join(parts[0], parts[1], true, true);
}

static Code typed_string(Compiler& c, const Expr& e, Type* to) {
    bool wide = to->wide;
    Type* from = e.type;
    if (e.literal && wide) {
        return c.literal(utf16_literal(e.text));
    }
    if (e.constant && from == c.b.ch && !e.text.empty() && !wide) return c.literal(e.text);
    Code code = e.code;
    bool input_wide = from->wide;
    if (from->kind == Kind::Pointer || from->kind == Kind::Array) input_wide = from->base->wide;
    if (from->kind != Kind::String) {
        // Only a zero-based character array has C-string semantics. Other
        // lower bounds preserve the whole array, including embedded NULs.
        Vec<Code> args{code};
        if (from->kind == Kind::Array && from->low != 0)
            args = {cpp::query(code, "data"), cpp::name(std::to_string(from->high - from->low + 1))};
        code = input_wide ? cpp::compute("PsWide", args) : cpp::compute("PsStr", args);
    }
    if (input_wide == wide) return code;
    if (wide) {
        if (Code direct = widened(c, code)) return direct;
        return cpp::compute("PsWide", {code});
    }
    return to->code_page == cp_utf8 ? cpp::compute("ps_utf8_encode", {code}) : cpp::compute("ps_narrow", {code});
}

static Code method_value(Parser& p, Routine* r, const Expr& e, StringView type) {
    Code self = e.rest->receiver ? e.rest->receiver : cpp::name("ps_self");
    if (r->class_method && e.owner && e.owner->kind == Kind::Class) {
        // A nonvirtual class callback can carry an explicitly nil Self.
        if (!e.nil_receiver || r->slot >= 0) self = p.pointer_query("ps_class", {self});
    } else if (!r->class_method && r->owner->record_receiver() && !cpp::is(self, "ps_self")) self = cpp::receiver(self);
    Code fn = cpp::cast("PsCode", cpp::address(cpp::name(r)));
    if (r->slot >= 0 && !e.inherited) {
        bool iface = r->owner->kind == Kind::Interface;
        auto get = [&](Code obj) {
            String slot = std::to_string(r->slot);
            return iface ? cpp::checked("ps_interface_code", {obj, r->owner->interface_id(), slot})
                         : p.pointer_query("ps_method", {obj, slot});
        };
        if (iface) self = cpp::cast("PsObject*", self);
        if (e.acts()) {
            Code object = cpp::name("ps_obj");
            return cpp::sequence({cpp::bind(Node::Copy, object, self)}, cpp::compute(type, {get(object), object}), true);
        }
        fn = get(self);
    }
    return cpp::compute(type, {fn, self});
}

// Only nested routines use the adapter's frame pointer.
static Code nested_value(Routine* r, Routine* caller, Type* t, At at) {
    String params = "void* ps_env", args, frame, target = r->cpp;
    for (usize i = 0; i < r->params.size(); ++i) {
        String name = "a" + std::to_string(i);
        params += "," + param_type(r->params[i]) + " " + name;
        args += (i ? "," : "") + name;
    }
    if (r->nested) {
        frame = nested_frame(caller, r, at);
        target = "((" + r->parent->cpp + "_frame*)ps_env)->" + target;
    }
    return cpp::make(t, {"(PsCode)+[](" + params + ")->" + r->result->cpp + "{return " + target + "(" + args + ");}",
                         frame.empty() ? String("nullptr") : "(void*)&" + frame});
}

// With -fwrapv, integer promotions to at least 32 bits preserve the low
// word of a sum, product or bitwise operation. Stop at checked operations,
// division and shifts, which can observe the high bits.
static Code low_word(Code x, int depth = 32) {
    if (!depth || (x->op != Op::Cast && x->op != Op::Binary)) return x;
    if (!x->type || x->type->kind != Kind::Int || x->type->bytes != 8) return x;
    if (x->op == Op::Cast) return x->detail & Node::Implicit ? low_word((*x)[0], depth - 1) : x;
    Code parts[]{low_word((*x)[0], depth - 1), low_word((*x)[1], depth - 1)};
    return parts[0] == (*x)[0] && parts[1] == (*x)[1] ? x : cpp::with(x, parts);
}

} // namespace convert_impl

// A bracketed list starts as a set. Converting its elements for an array
// can introduce calls even when the original elements were all constants.
void Parser::convert_elements(Expr& list, Type* element) {
    for (Expr& item : list.rest.edit().items) {
        item = convert(std::move(item), element);
        list.literal &= item.is_constant();
        list.demand.score |= item.demand.score;
    }
}

Expr Parser::convert(Expr e, Type* t, bool cast, At site) {
    Type* from = e.type;
    if (!from || !t) fail("missing type in conversion");
    if (t != from) e = hold(std::move(e));
    auto result = [&](Code code) {
        Expr r(t, code);
        r.demand = e.demand;
        r.readonly = e.readonly;
        r.static_value = e.is_constant();
        if ((from->ordinal() || from->pointer() || from->real()) &&
            (t->ordinal() || t->pointer() || t->real()))
            r.accessor_cost = min(255u, e.scalar_cost() + 1);
        r.accessor_projection = e.accessor_projection;
        bool address = t->pointer() || t->kind == Kind::Dynamic || t->kind == Kind::Interface || t->kind == Kind::Proc;
        if (address && (e.numeric_address || (cast && e.constant && from->kind == Kind::Int))) {
            r.numeric_address = true;
            r.value = e.value;
        }
        if (from->pointer() && t->pointer()) {
            if (!e.lvalue) r.storage = e.storage;
        }
        return r;
    };
    if (t->kind != Kind::Proc && e.address && e.sym && e.sym->routine && e.sym->routine->nested && !e.sym->routine->external)
        error(*(e.origin ? e.origin : pos), "the address of a nested routine needs a nested procedural type");
    auto reinterpret = [&](Code place) { return cpp::prefix('*', cpp::pointer_cast(t, cpp::address(place))); };
    auto storage_view = [&] {
        Expr r = result(reinterpret(e.target()));
        r.lvalue = true;
        return r;
    };
    // A writable hard cast uses the conversion for reads, but assignments
    // and var arguments refer to the bits of the original variable.
    auto hard_cast = [&](Code value) {
        Expr r = result(value);
        if (cast && e.lvalue) {
            r.lvalue = true;
            r.code = cpp::place(value, reinterpret(e.target()));
        }
        return r;
    };
    auto invalid = [&]() -> void {
        error(*(e.origin ? e.origin : pos), "incompatible types, expected '" + display_type(t) +
              "' but got '" + display_type(from) + "'");
    };
    bool stored = passes_address(e, b.ptr, t, pos->mode) || (t == b.vararg && !e.bare_routine() && !pos->mode.classic_procvars);
    if (!cast && !e.is_type && !stored && from->kind == Kind::Proc && t->kind != Kind::Proc && t->kind != Kind::Untyped)
        return convert(call(std::move(e), {}), t, false, site);
    if (e.closure && t->kind == Kind::Proc) {
        if (!matching(t->params, from->params) || !same_storage(t->result, from->result) ||
            procedure_abi(t->convention) != procedure_abi(from->convention)) invalid();
        if (t->reference) {
            e.type = t;
            e.closure = nullptr;
            return e;
        }
        return result(c.closure(e.closure, t));
    }
    if (t->kind == Kind::Proc && e.sym && e.sym->routine) {
        Routine* r = callback_target(e, t, cast);
        // A parameterless function may return the callback.
        if (!r && e.bare_routine() && e.sym->routine->result->kind == Kind::Proc) {
            e.address = false;
            e.type = e.sym->type;
            return convert(call(std::move(e), {}), t, false, site);
        }
        if (!r) error(*(e.origin ? e.origin : pos), "incompatible signature for routine '" + e.sym->name + "'",
                      e.sym->at, "routine declared here");
        if (t->nested) {
            if (!r->nested) c.reference(r);
            return result(convert_impl::nested_value(r, proc, t, e.origin ? e.origin : pos));
        }
        if (r->nested) fail("nested routine cannot escape its enclosing routine");
        c.reference(r);
        if (!r->class_method) keep_receiver(e, e.origin ? e.origin : pos);
        if (t->reference) {
            Type plain = *t;
            plain.reference = false;
            plain.of_object = r->owner && !r->is_static;
            plain.cpp = proc_signature(&plain);
            Code target = plain.of_object ? convert_impl::method_value(*this, r, e, plain.cpp)
                                          : cpp::cast(cpp::Fragment(plain.cpp), cpp::address(cpp::name(r)));
            return result(cpp::acting(cpp::make(t, {target})));
        }
        if (t->of_object) return result(convert_impl::method_value(*this, r, e, t->cpp));
        Expr proc = result(cpp::cast(t, cpp::address(cpp::name(r))));
        proc.storage = r->sym;
        return proc;
    }
    if (t == b.vararg && from != t) return variant_argument(std::move(e));
    if (e.is_type && from->kind == Kind::Interface && !cast && t != from)
        return convert(c.interface_value(from, e.origin ? e.origin : pos), t);
    if (e.is_type) {
        if (cast && from->kind == Kind::Class && t->kind == Kind::Pointer)
            return result(cpp::cast(t, from->class_table()));
        if (from->kind == Kind::Class && (t->kind == Kind::ClassRef || t == b.ptr)) {
            if (!cast && t != b.ptr && !inherits(from, t->base, binding_limit)) invalid();
            return result(from->class_table());
        }
        if (from->kind != Kind::Class)
            error(*(e.origin ? e.origin : pos), "expected a value, got a type name '" + display_type(from) + "'");
        invalid();
    }
    if (from != t) {
        At at = e.origin ? e.origin : pos;
        if (cast && overloadable("explicit", from, t))
            if (auto overloaded = operator_call(at, "explicit", {e}, t)) return std::move(*overloaded);
        if (overloadable(":=", from, t))
            if (auto overloaded = operator_call(at, ":=", {e}, t)) return std::move(*overloaded);
    }
    if (cast && t->ordinal()) {
        if (e.numeric_address && t->kind == Kind::Int && (from == b.nil || from->kind == Kind::Pointer))
            return convert(ordinal_value(b.u64, e.value, false), t, true);
        // A byte string constant can be read as an ordinal of the same size.
        // Both supported targets put the first byte in the low bits.
        if (!constant_context && from->byte_string() && e.literal && !e.typed_text &&
            (e.byte_literal || e.readonly) && e.text.size() == usize(t->bytes)) {
            u64 bits = 0;
            for (usize i = 0; i < e.text.size(); ++i) bits |= u64(u8(e.text[i])) << (8 * i);
            return convert(ordinal_value(b.u64, i64(bits), false), t, true);
        }
        if (e.constant) {
            e.literal = false;
            e.unsigned_bits = t->uns;
            e.explicit_ordinal = true;
        }
        if (from != t && !e.demand.bound) e.demand.calllike = false;
        e.demand.bound = e.demand.narrow_result = false;
    }
    if (cast && t->str() && e.literal) e.typed_text = true;
    // Constant expressions cannot reinterpret bits between integer and real types.
    if (constant_context && cast && ((from->real() && t->ordinal()) || (from->ordinal() && t->real())))
        error(*(e.origin ? e.origin : pos), "integer/real typecast is not a constant expression");
    if ((t->str() || t->kind == Kind::Bool) && renamed(from, t)) e.type = t;
    if (e.type == t || t == b.untyped) {
        if (cast && e.address) {
            // An explicit pointer cast resolves the routine address.
            e.address = false;
            e.sym = nullptr;
        }
        if (cast) e.untyped_address = false;
        return e;
    }
    if (from->kind == Kind::Void) invalid();
    // Record casts such as TVarData expose the raw Variant layout.
    if ((from == b.variant || t == b.variant) && !(cast && (from->kind == Kind::Record || t->kind == Kind::Record))) {
        auto value = t == b.variant ? variant::from_value(*this, e) : variant::to_value(*this, e, t);
        if (!value) invalid();
        return std::move(*value);
    }
    if (from->object_type && object_upcast(from, t)) {
        // Copy the base if the object is a temporary.
        Code base = cpp::stored(cpp::compute("static_cast<const " + t->cpp + "&>", {e.code}));
        return result(e.lvalue || e.kept ? base : cpp::make(t, {base}));
    }
    if (t->kind == Kind::Interface) {
        auto object = [&] { return cpp::cast("PsObject*", e.code); };
        if (from == b.nil) return result(cpp::braces(t));
        if (cast && from->kind == Kind::Pointer) {
            Code value = cpp::make(t, {object()});
            return result(t->raw_interface ? value : cpp::acting(value)); // _AddRef can run user code
        }
        if (from->kind != Kind::Class && from->kind != Kind::Interface) invalid();
        if (from->kind == Kind::Class ? !implements(from, t, binding_limit) : !cast && !inherits(from, t, binding_limit)) invalid();
        // An upcast uses the same handle. Copying it here would call _AddRef.
        if (from->kind == Kind::Interface && inherits(from, t)) {
            e.type = t;
            return e;
        }
        Expr r = result(cpp::call((from->kind == Kind::Interface ? "ps_other_interface<" : "ps_interface<") + t->cpp + ">", {object(), t->interface_id()}));
        r.releases = cast && !t->raw_interface;
        return r;
    }
    if (cast && from->kind == Kind::Interface && (t->kind == Kind::Pointer || (t->kind == Kind::Int && t->bytes == 8))) {
        // Interface storage contains only the object pointer.
        Expr r = result(e.lvalue ? reinterpret(e.code) : cpp::cast(t, cpp::cast("PsObject*", e.code)));
        r.lvalue = e.lvalue;
        return r;
    }
    if (from == b.nil) {
        if (t->kind == Kind::Dynamic || (t->kind == Kind::Proc && !t->plain_code())) return result(cpp::braces(t));
        if (t->pointer() || t->kind == Kind::Proc || (cast && t->ordinal())) return result(cpp::cast(t, cpp::name("nullptr"), !t->ordinal()));
        invalid();
    }
    if (cast && from == b.untyped) {
        if (!e.lvalue) invalid();
        return storage_view();
    }
    if (t->kind == Kind::Dynamic && from->kind == Kind::Pointer && (cast || from == b.ptr)) {
        if (e.lvalue) return storage_view();
        return result(cpp::array_from_pointer(t, cpp::cast("void*", e.code)));
    }
    if (t->kind == Kind::Dynamic && e.array_constructor) {
        convert_elements(e, t->base);
        Vec<Code> items;
        for (const Expr& item : e.rest->items) items.push_back(item.code);
        return result(cpp::braces(t, items));
    }
    if (!cast && (t->kind == Kind::Array || t->kind == Kind::Dynamic) && t->kind == from->kind &&
        !same_storage(t, from, !pos->mode.delphi)) invalid();
    // Truncate or zero-pad text to the array length.
    if (!cast && character_array(t) && (from->str() || (from->kind == Kind::Char && (e.constant || !(from->wide || t->base->wide)))))
        return result(cpp::compute("ps_char_array<" + t->cpp + ">", {convert_impl::typed_string(c, e, t->base)}));
    if (!cast && t->kind == Kind::Array && from->kind == Kind::Pointer && from->base && same_storage(from->base, t->base))
        return result(cpp::prefix('*', cpp::pointer_cast(t, e.code)));
    if (t->kind == Kind::Set && from->kind == Kind::Set) {
        Type* element = e.set_base(b.set);
        if (!cast && element && !compatible_ordinal(t->base, element)) invalid();
        return result(cpp::make(t, {e.code}));
    }
    if (t->str()) {
        if (from->text()) {
            if (t->byte_string() && from->byte_string()) {
                // RawByteString preserves the original handle, including the
                // code page. A raw cast of a literal keeps its declared type.
                if (t->code_page == cp_none || from->code_page == cp_none || t->code_page == from->code_page || e.literal) {
                    if (!(cast && e.literal && t->code_page == cp_none)) e.type = t;
                    return e;
                }
                return result(t->code_page == cp_utf8 ? cpp::compute("ps_utf8_encode", {e.code}) : cpp::compute("ps_narrow", {e.code}));
            }
            Code code = convert_impl::typed_string(c, e, t);
            if (t->kind == Kind::ShortString) code = cpp::make(t, {code});
            Expr r = result(code);
            r.literal = e.literal;
            r.typed_text = e.typed_text;
            r.text = e.text;
            return r;
        }
        if (cast && from->kind == Kind::Pointer) {
            Type* chars = t->wide ? b.pwide : b.pchar;
            if (t->kind == Kind::String) {
                // Index writes must detach the original handle, not a retained copy.
                if (e.lvalue) return storage_view();
                Code data = cpp::cast(chars, cpp::call("ps_retain", {e.code}));
                return result(cpp::make(t, {cpp::name("nullptr"), data}));
            }
            if (from == b.ptr) return result(cpp::make(t, {cpp::cast(chars, e.code)}));
        }
        invalid();
    }
    if (t->kind == Kind::Char && from->str() && e.literal) {
        auto units = utf16_literal(e.text);
        if (units.size() != 1 || (units[0] > 255 && !t->wide)) invalid();
        Expr r = ordinal_value(t, units[0]);
        r.text = e.text;
        return r;
    }
    if (convert_impl::character_pointer(t) && from->kind == Kind::Char && e.constant) {
        if (t->base->wide)
            return result(cpp::cast("char16_t*", cpp::text(wide_literal({u16(e.value)}), Level::Primary)));
        String bytes;
        if (from->wide) put_utf8(bytes, u16(e.value));
        else bytes += char(e.value);
        return result(cpp::cast("char*", cpp::text(quoted(bytes), Level::Primary)));
    }
    if (convert_impl::character_pointer(t) && from->str() && e.literal) {
        if (cast && constant_context) invalid();
        if (t->base->wide) return result(cpp::cast("char16_t*", cpp::text(wide_literal(utf16_literal(e.text)), Level::Primary)));
        return result(cpp::cast("char*", cpp::text(quoted(e.text), Level::Primary)));
    }
    bool handle = from->kind == Kind::String || from->kind == Kind::Dynamic;
    if ((t->kind == Kind::Pointer && (from->str() || from->array())) ||
        (cast && handle && t->kind == Kind::Int && t->bytes == type_bytes(b.ptr))) {
        if (!cast && !(from->kind == Kind::Array && from->low == 0 && same_storage(from->base, t->base)) &&
            !(from->kind == Kind::Dynamic && t == b.ptr)) invalid();
        bool chars = from->str() && convert_impl::character_pointer(t) && from->wide == t->base->wide;
        if (chars && from->kind == Kind::ShortString) invalid();
        // Fixed arrays and short strings store the bytes inside the variable.
        // Open arrays borrow their storage from the caller.
        if (e.lvalue && (from->kind == Kind::Array || from->kind == Kind::ShortString)) cpp::expose(e.code);
        if (from->kind != Kind::Open) keep(e, e.origin ? e.origin : pos);
        // Only a matching character pointer needs a terminator for an empty string.
        if (chars) return result(cpp::query(e.code, "data"));
        Code value = cpp::cast(t, cpp::query(e.code, "raw"));
        if (handle) return hard_cast(value);
        return result(value);
    }
    // Reinterpret lvalues in place and bit-copy temporaries.
    if (cast && (t->kind == Kind::Record || from->kind == Kind::Record ||
                 t->kind == Kind::Array || t->kind == Kind::Set || from->kind == Kind::Set ||
                 (from->kind == Kind::Array && (t->ordinal() || t->real())))) {
        if (type_bytes(t) != type_bytes(from)) invalid();
        if (!e.lvalue) return result(cpp::compute("std::bit_cast<" + t->cpp + ">", {e.code}));
        return storage_view();
    }
    if (!cast && t->ordinal() && from->ordinal() && !compatible_ordinal(t, from)) invalid();
    if (t->real() && from->ordinal() && from->kind != Kind::Int) invalid();
    if (cast && t->kind == Kind::Int && from->currency) return result(cpp::cast(t, e.code));
    if (t->ordinal() && from->real()) {
        // Delphi hard casts reinterpret bits. Use Trunc or Round for numeric conversion.
        if (!cast || t->kind != Kind::Int || (t->bytes != 4 && t->bytes != 8) ||
            (!e.literal && t->bytes != from->bytes)) invalid();
        if (e.real) {
            double d = x87_to_f64(*e.real);
            i64 bits = t->bytes == 8 ? std::bit_cast<i64>(d) :
                t->uns ? i64(std::bit_cast<u32>(float(d))) : i64(std::bit_cast<i32>(float(d)));
            return ordinal_value(t, bits, false);
        }
        return hard_cast(cpp::compute("std::bit_cast<" + t->cpp + ">", {cpp::cast(from, e.code)}));
    }
    if (t->real() && (e.constant || e.real)) {
        X87Bits v;
        if (e.real) v = *e.real;
        else {
            bool neg = !from->uns && e.value < 0;
            v = x87_from_u64(neg ? u64(0) - u64(e.value) : u64(e.value), neg);
        }
        if (t->currency) {
            double scaled = x87_to_f64(v) * 10000;
            i64 n = e.constant || (e.literal && e.real) ? convert_impl::currency_literal(v)
                  : scaled >= 0x1p63 ? INT64_MAX : scaled < -0x1p63 ? INT64_MIN : i64(std::nearbyint(scaled));
            Expr r = result(cpp::compute("PsCurrency::raw", {n == INT64_MIN ? String("INT64_MIN") : std::to_string(n) + "LL"}));
            X87Bits exact;
            x87_fold('/', x87_from_u64(n < 0 ? 0 - u64(n) : u64(n), n < 0), x87_from_u64(10000, false), &exact);
            r.real = exact;
            r.demand.constant = true;
            return r;
        }
        if (t->bytes == 4) {
            bool legacy = (e.origin ? e.origin : pos)->mode.pc24;
            v = x87_from_double(legacy ? convert_impl::single_constant(v) : float(x87_to_f64(v)));
        } else if (!t->extended) v = x87_from_double(x87_to_f64(v));
        Expr r = result(real_code(v, t->bytes == 4));
        r.real = v;
        r.demand.constant = true;
        return r;
    }
    bool checked = !cast && (site ? site : pos)->mode.range_check;
    if (from->kind == Kind::Bool && t->kind == Kind::Bool) {
        if (e.constant) {
            if (checked && !t->wide_bool() && (e.value ? t->high < 1 : t->low > 0))
                fail("constant outside range of '" + t->name + "'");
            return ordinal_value(t, !e.value ? 0 : t->wide_bool() ? -1 : 1, false);
        }
        // Explicit casts between equal-width Boolean variables preserve the bits.
        if (cast && t->bytes == from->bytes) return hard_cast(cpp::cast(t, e.code));
        Code value = cpp::cast("bool", e.code);
        // Ord uses the Boolean's storage type. Keep its width even when
        // true is 1 (Boolean16/32/64) rather than -1 (WordBool etc.).
        if (t->wide_bool()) value = cpp::prefix('-', value);
        if (!t->native_bool()) value = cpp::cast(t, value, true);
        return result(value);
    }
    if (t->ordinal() && e.constant) {
        if (checked) {
            __int128 value = from->wide_ordinal(e.value);
            if (value < t->wide_ordinal(t->low) || value > t->wide_ordinal(t->high))
                fail("constant outside range of '" + t->name + "'");
        }
        unsigned bits = t->bytes * 8;
        u64 n = u64(e.value);
        if (bits < 64) n &= (u64(1) << bits) - 1;
        if (!t->uns && bits < 64 && n >> (bits - 1)) n |= (~u64(0)) << bits;
        Expr r = ordinal_value(t, i64(n), false);
        r.explicit_ordinal = cast;
        return r;
    }
    if (checked && from->ordinal() && t->ordinal() &&
        (t->bytes < from->bytes || t->uns != from->uns || t->base)) {
        return result(cpp::checked("ps_checked_cast<" + t->cpp + ">",
            {e.code, promoted_number(t, t->low), promoted_number(t, t->high)}));
    }
    if (!cast && t->pointer() && from->pointer() && from != b.ptr && t != b.ptr &&
        !e.untyped_address && !b.objc_conversion(from, t) &&
        !convert_impl::pointer_assignment(from, t, binding_limit)) invalid();
    if (!cast && t->kind == Kind::Class && from->kind == Kind::Interface) invalid();
    if (t->kind == Kind::Proc && t->reference && from->kind == Kind::Proc && !from->reference &&
        matching(t->params, from->params) && same_storage(t->result, from->result))
        return result(cpp::make(t, {e.code}));
    if (!cast && t->kind == Kind::Proc && !same_storage(t, from) &&
        (!pos->mode.pointer_to_procvar || !t->plain_code() || (from != b.ptr && !e.untyped_address))) invalid();
    if (!cast && t->kind == Kind::BinaryFile && from->kind == Kind::BinaryFile &&
        t->base && from->base && t->base != from->base) invalid();
    if (t->cpp == from->cpp) {
        e.type = t;
        if (cast) e.untyped_address = false;
        return e;
    }
    if (t->kind == Kind::Class && from->kind == Kind::Interface)
        return result(cpp::cast(t, cpp::cast("PsObject*", e.code)));
    if (t->kind == Kind::Proc && from->kind == Kind::Proc && ((t->of_object && from->of_object) || (t->nested && from->nested))) {
        return result(cpp::make(t, {e.code}));
    }
    if (((t->ordinal() || t->real()) && (from->ordinal() || from->real())) ||
        (t->pointer() && from->pointer()) || (t->kind == Kind::Proc && (from->pointer() || from->kind == Kind::Proc)) ||
        (t == b.ptr && from->kind == Kind::Proc) ||
        (cast && (t->ordinal() || t->pointer()) && (from->ordinal() || from->pointer() || from->kind == Kind::Proc))) {
        Code value = e.code;
        if (t->kind == Kind::Int && t->bytes <= 4 && from->kind == Kind::Int && from->bytes == 8)
            value = convert_impl::low_word(value);
        if (from == b.ch && t->bytes > 1) value = cpp::cast("unsigned char", value);
        if ((from->pointer() && t->ordinal()) || (from->ordinal() && t->pointer())) value = cpp::cast("uintptr_t", value);
        // C++ performs these conversions by itself, except for a cast to Boolean.
        bool numeric = native(t).bytes && native(from).bytes && t->kind != Kind::Bool;
        bool upcast = (from->kind == Kind::Class && t->kind == Kind::Class && inherits(from, t)) ||
                      (t == b.ptr && (from->kind == Kind::Class || from->kind == Kind::Pointer));
        Code converted = cpp::cast(t, value, numeric || upcast);
        return t->bytes == from->bytes && !t->real() && !from->real() ? hard_cast(converted) : result(converted);
    }
    invalid();
    return {};
}

// In array of const, TVarRec stores some operands by address, so the
// converted values must survive until the call returns.
Expr Parser::variant_argument(Expr e) {
    enum { vtInteger, vtBoolean, vtChar, vtExtended, vtString, vtPointer, vtPChar, vtObject, vtClass, vtWideChar, vtPWideChar, vtAnsiString,
           vtCurrency, vtVariant, vtInterface, vtWideString, vtInt64, vtQWord, vtUnicodeString };
    Type* t = e.type;
    if (e.is_type && t->kind == Kind::Class) e = convert(std::move(e), c.meta(t)), t = e.type;
    int kind = -1;
    bool address = false;
    Type* as = t;
    switch (t->kind) {
    case Kind::Int:
        kind = t->bytes < 8 ? vtInteger : t->uns ? vtQWord : vtInt64;
        address = t->bytes == 8;
        if (!address) as = b.i32;
        break;
    case Kind::Enum: kind = vtInteger; break;
    case Kind::Bool: kind = vtBoolean, as = b.boolean; break;
    case Kind::Char: kind = t->wide ? vtWideChar : vtChar; break;
    case Kind::Float:
        kind = t->currency ? vtCurrency : vtExtended;
        address = true;
        if (!t->currency) as = b.extended;
        break;
    case Kind::String: kind = t->wide ? vtUnicodeString : vtAnsiString; break;
    case Kind::ShortString:
        kind = vtString;
        address = true;
        as = b.shortstr;
        break;
    case Kind::Array:
        if (character_array(t)) kind = t->base->wide ? vtPWideChar : vtPChar, as = t->base->wide ? b.pwide : b.pchar;
        break;
    case Kind::Pointer:
        kind = t->base->kind == Kind::Char ? t->base->wide ? vtPWideChar : vtPChar : vtPointer;
        break;
    case Kind::Nil: kind = vtPointer, as = b.ptr; break;
    case Kind::Proc: if (!t->of_object && !t->reference) kind = vtPointer, as = b.ptr; break;
    case Kind::Class: kind = vtObject; break;
    case Kind::ClassRef: kind = vtClass; break;
    case Kind::Interface: kind = vtInterface; break;
    case Kind::Variant: kind = vtVariant, address = true; break;
    default: break;
    }
    if (kind < 0) error(*(e.origin ? e.origin : pos), "cannot pass '" + display_type(t) + "' in an array of const");
    // Preserve all 32 bits of a Cardinal in the Integer field.
    bool checked = e.constant && !pos->mode.delphi;
    if (as != t) e = convert(std::move(e), as, t->kind == Kind::Proc || (t->kind == Kind::Int && !checked));
    // TVarRec borrows variables by address and stores an interface's object
    // pointer directly. Moving a live interface into a slot would clear it.
    if (address && e.lvalue) cpp::expose(e.code);
    else if (!e.is_constant() && !e.kept &&
             (address || e.type->str() || (e.type->kind == Kind::Interface && !e.lvalue)))
        e.code = keep(e.code, e.type, e.origin ? e.origin : pos);
    Expr r(b.vararg, cpp::compute((address ? "ps_vararg_at<" : "ps_vararg<") + b.vararg->cpp + ">",
                               {std::to_string(kind), e.code}));
    r.demand = e.demand;
    r.static_value = e.is_constant();
    return r;
}

Expr Parser::constant_value(Type* expected, bool class_argument) {
    At at = pos;
    constant_context = true;
    Expr value = expression(0, expected);
    constant_context = false;
    if (value.is_type && value.type->kind == Kind::Interface) value = c.interface_value(value.type, at);
    if (class_argument && value.is_type && value.type->kind == Kind::Class) return value;
    // Only typed constants may contain linker-resolved addresses.
    Symbol* s = value.storage;
    bool fixed = s && (s->typed_const || (s->routine && !s->routine->nested) ||
        (s->role == Role::Var && !s->threadvar && !s->frame()));
    bool address = expected && !value.lvalue &&
        ((fixed && (expected->pointer() || expected->kind == Kind::Proc)) ||
         (value.is_type && value.type->kind == Kind::Class && expected->kind == Kind::ClassRef));
    if (!value.is_constant() && !address) error(*at, "expected a constant expression");
    return value;
}

// A record that C++ can initialize member by member: no variant parts and
// no constructors for lifetime operators, here or in a field.
static bool plain_record(const Type* t) {
    if (t->kind == Kind::Array) return plain_record(t->base);
    if (t->kind != Kind::Record) return true;
    if (t->base || t->object_type || t->custom_lifetime || objects::own_lifetime(t)) return false;
    return none_of(t->fields, [](const Symbol* f) { return f->variant >= 0 || !plain_record(f->type); });
}

Expr Parser::initialize(Type* t) {
    bool dynamic = t->kind == Kind::Dynamic;
    bool brackets = dynamic && pos->mode.delphi;
    if ((dynamic || t->kind == Kind::Array) && take(brackets ? "[" : "(")) {
        const char* close = brackets ? "]" : ")";
        Vec<Code> items;
        u64 count = u64(t->high) - u64(t->low) + 1, n = 0;
        unsigned __int128 packed = 0;
        unsigned used = 0;
        while (!is(close)) {
            if (!dynamic && ++n > count) fail("too many elements in array initializer");
            Expr item = initialize(t->base);
            if (!t->element_bits) items.push_back(item.code);
            else {
                if (!item.constant) fail("expected an ordinal constant for a bitpacked element");
                u64 mask = (u64(1) << t->element_bits) - 1;
                packed |= static_cast<unsigned __int128>(item.value & mask) << used;
                used += t->element_bits;
                while (used >= 8) {
                    items.push_back(cpp::number(cpp::literal_int, u8(packed)));
                    packed >>= 8;
                    used -= 8;
                }
            }
            if (!take(",")) break;
        }
        expect(close);
        if (dynamic) return Expr(t, cpp::braces(t, items));
        if (n != count) fail("incomplete array initializer");
        if (used) items.push_back(cpp::number(cpp::literal_int, u8(packed)));
        return Expr(t, cpp::braces(t, {cpp::list(items)}));
    }
    if (t->kind == Kind::Record && take("(")) {
        bool plain = plain_record(t);
        Code whole = plain ? nullptr : fresh();
        Vec<Code> parts;
        if (!plain) parts = {cpp::name(t->cpp + " "), whole, cpp::name("{};")};
        usize field = 0;
        while (!take(")")) {
            At id = ident();
            auto* member = t->member(id->text());
            if (!member || member->role != Role::Field) error(*id, "expected record field '" + id->text() + "'");
            // Regular fields must follow declaration order. Overlapping variant
            // fields can appear in any order.
            if (member->variant >= 0) field = t->fields.size();
            else {
                while (field < t->fields.size() && t->fields[field] != member) ++field;
                if (field == t->fields.size()) error(*id, "initialize record fields once in declaration order");
                ++field;
            }
            expect(":");
            // Braces reject the implicit conversions that an assignment allows.
            Code value = initialize(member->type).code;
            if (!plain) parts.push_back(whole);
            parts.push_back(cpp::name("." + member->field_path() + "="));
            parts.push_back(plain ? value : cpp::assigned(value));
            parts.push_back(plain ? cpp::name(",") : cpp::name(";"));
            if (!take(";")) { expect(")"); break; }
        }
        Code fields = cpp::splice(Level::Loose, parts);
        return Expr(t, plain ? cpp::braces(t, {fields}) : cpp::sequence({fields}, whole, true));
    }
    At at = pos;
    Expr value = constant_value(t);
    // Expand literals into writable array elements.
    if (character_array(t) && (value.literal || value.constant) && (value.type->str() || value.type->kind == Kind::Char)) {
        Vec<u16> units;
        if (value.constant) units.push_back(u16(value.value));
        else if (t->base->wide) units = utf16_literal(value.text);
        else for (u8 c : value.text) units.push_back(c);
        if (i64(units.size()) > t->high - t->low + 1) error(*at, "string initializer too long");
        Vec<Code> items;
        for (u16 x : units) {
            Code item = cpp::number(cpp::literal_int, x);
            // Plain char may have different signedness on the target.
            if (x >= 128 && !t->base->wide) item = cpp::cast(t->base, item);
            items.push_back(item);
        }
        return Expr(t, cpp::braces(t, {cpp::list(items)}));
    }
    // Textual GUID literals are valid only in declarations.
    if (t == b.guid && value.literal && !value.typed_text && value.type->str()) {
        String guid = guid_text(value.text);
        if (guid.empty()) error(*at, "expected a GUID of the form '{xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}'");
        return c.guid_value(guid);
    }
    return convert(std::move(value), t);
}

} // namespace Ftl::Pascal
