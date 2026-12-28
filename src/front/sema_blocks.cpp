// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include "front/parser_impl.h"

namespace Ftl {

// Apple Blocks ABI, 64-bit, without the optional Objective-C signature.
// libSystem bit-copies a stack literal before calling its copy helper.
// Only owned fields need work. Nested blocks and forwarding cells belong
// to libSystem, C++ objects use the same operations as lambda captures.
namespace {
constexpr int block_copy_dispose = 1 << 25, block_ctor = 1 << 26, block_global = 1 << 28;
constexpr int block_field_block = 7, block_field_byref = 8;
}

Func* Parser::block_helper(Type* storage, ListRef<BlockField> fields, bool copy, SrcLoc loc) {
    Type* p = ptr(storage);
    String name = copy ? "__block_copy." : "__block_dispose.";
    name += std::to_string(global_serial_++);
    Func* f = internal_func(interner().intern(name), void_type, copy ? Vec<Type*>{p, p} : Vec<Type*>{p});
    InFunc in_helper(*this, f);
    f->loc = loc;
    f->body = mk_stmt(StmtKind::Block, loc);
    for (usize i = 0; i < fields.size(); ++i) {
        const auto& [offset, ty, kind] = fields[copy ? i : fields.size() - i - 1];
        auto field = [&](usize j) { return member(deref(var_ref(f->params[j], loc), loc), offset, ty); };
        usize mark = temps_.size();
        Expr* src = field(copy ? 1 : 0);
        Expr* op;
        if (kind) {
            Expr* flag = int_lit(kind, int_type, loc);
            op = copy ? rt_call("__darwin__Block_object_assign", {addr_of(field(0)), src, flag}, loc)
                      : rt_call("__darwin__Block_object_dispose", {src, flag}, loc);
        } else if (copy) {
            // A cell moves once to the heap. An ordinary capture can be
            // copied repeatedly from the same live stack block.
            if (storage->kind == TypeKind::Array) src = as_xvalue(src);
            op = capture_init(field(0), src, false, loc);
        } else op = destroy_any(src);
        if (op) f->body->list().push_back(expr_stmt(with_temps(mark, op), loc));
    }
    return f;
}

Expr* Parser::block_literal(LambdaCtx* L, Var* tmp, Expr* captures, SrcLoc loc) {
    Type* ty = darwin_block_pointer(visible_func_type(L->fn));
    if (unevaluated()) return int_lit(0, ty, loc);
    Type* st = L->cls;
    if (st->align > 16) fatal(loc, "over-aligned block capture is not supported");
    bool global = !tmp;
    int flags = global ? block_global : 0;
    Vec<BlockField> fields;
    for (const auto& c : L->caps) {
        const Field& fd = st->sd->fields[c.field];
        int kind = c.var->block_cell ? block_field_byref : fd.ty->block_signature() ? block_field_block : 0;
        if (!kind && trivial_copy_type(fd.ty) && !elem_needs_dtor(fd.ty)) continue;
        if (!kind) flags |= block_ctor;
        fields.push_back({fd.offset, fd.ty, kind});
    }
    auto callback = [&](Func* f) {
        Var* symbol = function_symbol(f);
        symbol->addr_taken = true; // callbacks may run on a foreign thread
        return symbol;
    };
    Var* desc = new_global("__block_desc." + std::to_string(global_serial_++), array(ulong_type, fields.empty() ? 2 : 4));
    desc->has_init = true;
    write_const(desc, ulong_type, int_lit(st->size, ulong_type, loc), 8);
    if (!fields.empty()) {
        flags |= block_copy_dispose;
        desc->relocs().push_back({16, -1, callback(block_helper(st, fields, true, loc))});
        desc->relocs().push_back({24, -1, callback(block_helper(st, fields, false, loc))});
    }
    Var*& isa = block_isa_[global];
    if (!isa) {
        isa = new_global(global ? "_NSConcreteGlobalBlock" : "_NSConcreteStackBlock", char_type);
        isa->external = isa->undefined = true;
    }
    Var* invoke = callback(L->fn);
    if (global) {
        Var* g = new_global("__block_literal." + std::to_string(global_serial_++), st);
        g->has_init = true;
        write_const(g, int_type, int_lit(flags, int_type, loc), 8);
        g->relocs() = {{0, -1, isa}, {16, -1, invoke}, {24, -1, desc}};
        return un(ExprKind::AddrOf, ty, var_ref(g, loc));
    }
    Expr* obj = var_ref(tmp, loc);
    auto put = [&](u32 off, Expr* e) { return assign(member(obj, off, e->ty), e); };
    Expr* init = put(0, addr_of(var_ref(isa, loc)));
    init = comma(init, put(8, int_lit(flags, ulong_type, loc)));
    init = comma(init, put(16, addr_of(var_ref(invoke, loc))));
    init = comma(init, put(24, addr_of(var_ref(desc, loc))));
    init = comma(init, captures);
    // Keep the conditional-expression construction guard (arm_flags),
    // but give the enclosing scope ownership of the capture destructors.
    if (cxx() && elem_needs_dtor(st)) {
        tmp->no_dtor = true;
        temps_.push_back(tmp);
        live_.push_back({tmp, depth()});
    }
    return comma(init, un(ExprKind::AddrOf, ty, obj));
}

// A __block variable starts inside a stack cell. The first Block_copy
// promotes the cell and updates its forwarding pointer. Even the declaring
// function must follow it on every access. Construction and destruction of
// the original C++ value still target the stack cell, via Var::at_ptr.
void Parser::block_storage(u32 name, Type* t, SrcLoc loc, Stmt* group) {
    if (t->kind == TypeKind::Array || t->kind == TypeKind::Ref)
        fatal(loc, "unsupported __block type '{}'", Types::display(t));
    if (t->align > 16) fatal(loc, "over-aligned __block variable is not supported");
    // Let ordinary local initialization reuse the declaration and build
    // the value directly in its cell, including after auto deduction.
    Var* v = self_decl_ = add_local(name, t, loc);
    self_decl_fn_ = fn_;
    self_decl_depth_ = depth();
    bool managed = !trivial_copy_type(t) || elem_needs_dtor(t);
    u32 align = max<u32>(8, t->align);
    u32 offset = ((managed ? 40 : 24) + align - 1) & ~(align - 1);
    u32 size = (offset + t->size + align - 1) & ~(align - 1);
    Var* cell = new_temp(array(ulong_type, size / 8), loc);
    cell->align = u16(align);
    cell->block_cell = true;
    Expr* obj = var_ref(cell, loc);
    auto put = [&](u32 off, Expr* e) { return assign(member(obj, off, e->ty), e); };
    Expr* init = put(0, int_lit(0, ulong_type, loc));
    init = comma(init, put(8, addr_of(obj)));
    init = comma(init, put(16, int_lit(managed ? block_copy_dispose : 0, int_type, loc)));
    init = comma(init, put(20, int_lit(size, uint_type, loc)));
    if (managed) {
        BlockField value{offset, t, 0};
        for (bool copy : {true, false}) {
            Func* f = block_helper(cell->ty, {value}, copy, loc);
            init = comma(init, put(copy ? 24 : 32, func_address(f, loc)));
        }
    }
    v->at_ptr = new_temp(ptr(t), loc);
    v->rare.own().byref = cell;
    v->rare.own().byref_offset = u8(offset);
    init = comma(init, assign(var_ref(v->at_ptr, loc), addr_of(member(obj, offset, t))));
    group->list().push_back(expr_stmt(init, loc));
    cell->rare.own().cleanup = rt("__ftl_byref_release");
    live_.push_back({cell, depth(), false, true});
}

Expr* Parser::block_value(Var* v, SrcLoc loc) {
    Var* cell = v->rare.get().byref;
    Expr* forwarded = member(use_var(cell, loc), 8, ptr(cell->ty));
    v->referenced = true;
    return member(deref(forwarded, loc), v->rare.get().byref_offset, v->ty);
}

}
