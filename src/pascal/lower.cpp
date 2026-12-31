// MIT License, see LICENSE
#include "pascal/body.h"

namespace Ftl::Pascal {

// Follow the source with plain newlines where possible. A directive is only
// needed to change files, go back or skip many lines.
void Lines::move(String& out, At at) {
    if (!at || !at->file) return;
    u32 to = at->line;
    if (file == at->file && line && to >= line && to - line <= 12) out.append(to - line, '\n');
    else {
        // Even an empty body buffer can follow a routine's opening brace.
        if (!out.ends_with('\n')) out += '\n';
        out += "#line " + std::to_string(to);
        if (file != at->file) out += " " + quoted(*at->file);
        out += '\n';
    }
    file = at->file;
    line = to;
}

void Lines::skip(StringView text) {
    if (text.find('\n') == StringView::npos) return;
    line = 0;
    // An anonymous routine carries its own markers.
    if (text.find("\n#line") != StringView::npos) file = nullptr;
}

} // namespace Ftl::Pascal

namespace Ftl::Pascal::body {

void schedule(Statement& s, Scheduler& order) {
    auto lower = [&](Expr& e, Code code) { if (code) e.code = order.lower(code); };
    const bool target = s.op == Op::Counted || s.op == Op::Update;
    for (Expr& e : s.args) lower(e, target && &e == &s.args[0] ? e.target() : e.code);
    if (s.store) {
        Expr &place = s.store->place, &value = s.store->value;
        // A setter's value is the whole assignment.
        if (s.store->kind == Assignment::AddressFirst) lower(place, cpp::address(place.target()));
        else if (s.store->kind == Assignment::ValueFirst) lower(place, place.target());
        lower(value, value.code);
    }
    for (Statement& part : s.parts) schedule(part, order);
}

// Write scheduled statements without further decisions.
struct Writer {
    Trees* trees;
    String out;
    Lines lines;
    bool direct_exit;
    bool label = false;

    // Write text and expressions in order.
    template<class... Parts> void add(const Parts&... parts) {
        auto one = [&](const auto& part) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(part)>, Code>) {
                usize start = out.size();
                cpp::write(out, part, trees);
                lines.skip(StringView(out).substr(start));
            } else out += part;
        };
        (one(parts), ...);
    }
    void store(const Assignment& a) {
        Code value = a.value.code;
        if (a.kind == Assignment::Setter) add(cpp::run(value));
        else if (a.kind == Assignment::AddressFirst) {
            add("{auto* ps_dst=", a.place.code, ";*ps_dst=", cpp::assigned(value), ";}");
        } else add(a.place.code, " = ", cpp::assigned(value), ";");
    }

    void transfer(const Statement& from, Op op) {
        for (auto* child = &from; child->parent; child = child->parent) {
            const Statement& s = *child->parent;
            if (s.loop() && op != Op::Exit) break;
            if (!s.protected_block() || child != &s.parts[0]) continue;
            add("{" + s.temp + "=" + std::to_string(transfer_bit(op)) + ";goto " + s.temp + "_done;}");
            return;
        }
        if (op != Op::Exit) out += op == Op::Break ? "break;" : "continue;";
        else if (direct_exit) out += "return;";
        else {
            // Read Result only after leaving inner scopes. Even a temporary
            // in a with statement can run a finalizer that changes it.
            label = true;
            out += "goto ps_return;";
        }
    }

    // Emit the contents of a block whose braces the caller supplies.
    void inside(const Statement& s) {
        if (s.op != Op::Block) return emit(s);
        for (auto& child : s.parts) emit(child);
    }

    static bool single(const Statement& s) {
        if (s.op == Op::Exit || s.op == Op::Break || s.op == Op::Continue) return !s.store;
        return s.op == Op::Call || s.op == Op::Store || s.op == Op::Goto || s.op == Op::Raise || s.op == Op::Reraise;
    }

    void nested(const Statement& s) {
        const Statement* only = &s;
        while (only->op == Op::Block && only->parts.size() == 1) only = &only->parts[0];
        if (single(*only)) return emit(*only);
        out += "{";
        inside(*only);
        out += "}";
    }

    void protected_block(const Statement& s) {
        const String& name = s.temp;
        bool cleanup = s.op == Op::Finally;
        out += "{";
        if (s.transfers) out += "int " + name + "=0;";
        if (cleanup) out += "std::exception_ptr ps_pending;PsException* ps_active=nullptr;";
        out += "try{";
        inside(s.parts[0]);
        out += "}catch(PsException& ps_ex){";
        if (cleanup) {
            // Retain the exception until the shared finally block completes.
            out += "ps_active=&ps_ex;ps_pending=std::current_exception();"
                   "}catch(...){ps_pending=std::current_exception();}";
        } else {
            out += "PsExceptionScope ps_handler(&ps_ex);";
            for (usize i = 1; i < s.parts.size(); ++i) {
                const auto& handler = s.parts[i];
                if (handler.match) out += "if(ps_is(ps_ex.object," + handler.match->vmt() + "))";
                out += "{";
                if (handler.symbol) {
                    const String& type = handler.match->cpp;
                    if (handler.symbol->boxed) out += handler.symbol->box_reference() + handler.symbol->cpp;
                    else out += type + " " + handler.symbol->cpp;
                    out += "=(" + type + ")ps_ex.object;";
                }
                emit(handler);
                out += handler.match ? "}else " : "}";
            }
            if (s.parts.back().match) out += "throw;";
            out += "}";
        }
        if (s.transfers) out += name + "_done:;";
        if (cleanup) {
            out += "PsExceptionScope ps_handler(ps_active);";
            inside(s.parts[1]);
            out += "if(ps_pending)std::rethrow_exception(ps_pending);";
        }
        for (auto op : {Op::Exit, Op::Break, Op::Continue}) {
            if (!(s.transfers & transfer_bit(op))) continue;
            out += "if(" + name + "==" + std::to_string(transfer_bit(op)) + ")";
            transfer(s, op);
        }
        out += "}";
    }

    void counted(const Statement& s) {
        // Evaluate both bounds once. Unsigned arithmetic keeps a single
        // back edge for Continue even at the ends of the ordinal range.
        const Expr &var = s.args[0], &first = s.args[1], &last = s.args[2];
        auto* t = var.type;
        const bool narrow = t->kind == Kind::Char && !t->wide, wide = t->bytes > 4;
        const String type = narrow ? "unsigned char" : t->cpp;
        const Code place = var.code;
        const String one = String(s.down ? "-1" : "+1") + (wide ? "ULL" : "u");
        auto bits = [&](i64 n) { return wide ? std::to_string(u64(n)) + "ULL" : std::to_string(u32(n)) + "u"; };
        auto bound = [&](const Expr& e, const char* name) {
            if (e.constant) return cpp::text(promoted_number(t, narrow ? i64(u8(e.value)) : e.value));
            return String(name);
        };
        bool runs = first.constant && last.constant &&
            (t->uns ? (s.down ? u64(first.value) >= u64(last.value) : u64(first.value) <= u64(last.value))
                    : (s.down ? first.value >= last.value : first.value <= last.value));
        out += "{";
        if (!first.constant || !last.constant) {
            out += type;
            if (!first.constant) add(" ps_lo=", cpp::assigned(first.code));
            if (!last.constant) add(first.constant ? " ps_hi=" : ",ps_hi=", cpp::assigned(last.code));
            out += ";";
        }
        if (!runs) out += "if(" + bound(first, "ps_lo") + (s.down ? ">=" : "<=") + bound(last, "ps_hi") + "){";
        add(wide ? "uint64_t" : "uint32_t", " ps_next=", first.constant ? bits(first.value) : "ps_lo", ";do{", place, "=ps_next;");
        inside(s.parts[0]);
        // Use < when the unsigned counter cannot wrap before the exclusive
        // bound. For signed counters even High(T) + 1 fits.
        bool increasing = !s.down && !t->uns && first.constant && first.value >= 0;
        add("}while((ps_next=", narrow ? "(unsigned char)" : "", place, one, increasing ? ")<" : ")!=",
            last.constant ? bits(i64(u64(last.value) + (s.down ? -1 : 1))) : "ps_hi" + one, ");");
        out += runs ? "}" : "}}";
    }

    void elements(const Statement& s) {
        const Expr& values = s.args[0];
        auto* t = values.type;
        const String& seq = s.temp;
        out += "{";
        out += values.lvalue && (t->kind == Kind::Array || t->kind == Kind::Record) ? "auto& " : "auto ";
        add(seq, "=", values.code, ";");
        if (s.op == Op::Enumerator) {
            String iter = seq + "_iter";
            add("auto ", iter, "=", s.args[1].code, ";");
            if (s.args[1].type->kind == Kind::Class) {
                out += "struct ps_guard{PsObject* p;~ps_guard(){ps_free(p);}} ps_owner{" + iter + "};";
                out += "if(" + iter + ")";
            }
            add("while(", s.args[2].code, "){");
        } else {
            String i = seq + "_i";
            if (t->kind == Kind::Set)
                out += "for(int " + i + "=" + std::to_string(t->low) + ";" + i + "<=" + std::to_string(t->high)
                    + ";++" + i + ")if(" + seq + ".has(" + i + ")){";
            else out += "for(long long " + i + "=0;" + i + "<" + seq + ".size();++" + i + "){"
                      + "auto&& " + seq + "_item=" + seq + "[" + i + "];";
        }
        if (s.store) store(*s.store);
        inside(s.parts[0]);
        out += "}}";
    }

    void choice(const Statement& s) {
        // A C++ switch would intercept Break intended for the enclosing loop.
        const Expr& selector = s.args[0];
        bool narrow = selector.type->kind == Kind::Char && !selector.type->wide;
        // No arm runs until all tests are done, so a variable needs no copy.
        bool named = selector.sym && !narrow && cpp::is(selector.code, selector.sym->cpp);
        Code value = named ? selector.code : cpp::name(s.temp);
        if (!named) {
            out += "{";
            add(CaseLabels::capture(value, selector));
        }
        for (auto& arm : s.parts) {
            bool tested = arm.op == Op::Arm;
            if (&arm != &s.parts[0]) out += "else";
            if (tested) add(&arm != &s.parts[0] ? " if(" : "if(", CaseLabels::test(value, arm.args), ")");
            out += "{";
            emit(arm);
            out += "}";
        }
        if (!named) out += "}";
    }

    void emit(const Statement& s) {
        if (s.op != Op::Block && s.op != Op::Empty) lines.move(out, s.at);
        switch (s.op) {
        case Op::Empty: break;
        case Op::Block:
            out += "{";
            inside(s);
            out += "}";
            break;
        case Op::List: case Op::Arm: case Op::Handler:
            if (s.parts.size() == 1) inside(s.parts[0]);
            else for (auto& child : s.parts) emit(child);
            break;
        case Op::Store: store(*s.store); break;
        case Op::Update: {
            add(s.args[0].packed_bits ? "{auto " : "{auto& ", s.temp, "=", s.args[0].code, ";");
            store(*s.store);
            out += "}";
            break;
        }
        case Op::Call: add(cpp::run(s.args[0].code)); break;
        case Op::If:
            add("if(", s.args[0].code, ")");
            nested(s.parts[0]);
            if (s.parts.size() > 1) {
                out += "else ";
                nested(s.parts[1]);
            }
            break;
        case Op::While:
            add("while(", s.args[0].code, ")");
            nested(s.parts[0]);
            break;
        case Op::Repeat:
            out += "do{";
            inside(s.parts[0]);
            add("}while(", cpp::prefix('!', s.args[0].code), ");");
            break;
        case Op::Counted: counted(s); break;
        case Op::Elements: case Op::Enumerator: elements(s); break;
        case Op::With:
            out += "{";
            for (usize i = 0; i < s.args.size(); ++i) {
                const auto& arg = s.args[i];
                // Bind record variables by reference and copy class pointers on entry.
                out += arg.lvalue && arg.type->kind == Kind::Record ? "auto& " : "auto ";
                add(s.temp, "_", std::to_string(i), "=", arg.code, ";");
            }
            inside(s.parts[0]);
            out += "}";
            break;
        case Op::Case: choice(s); break;
        case Op::Finally: case Op::Except: protected_block(s); break;
        case Op::Declare:
            if (s.symbol->boxed) {
                out += s.symbol->box_reference();
                if (!s.store) out += s.symbol->cpp + "=" + s.symbol->type->cpp + "{};";
            } else {
                out += s.symbol->type->cpp + " " + s.symbol->cpp + "{};";
                FinalizationOrder order;
                order.add(s.symbol->type);
                if (order.required())
                    out += "PsOrderedClear<" + s.symbol->type->cpp + "> " + s.symbol->cpp + "_clear{" + s.symbol->cpp + "};";
            }
            if (s.store) store(*s.store);
            break;
        case Op::Raise:
            // Evaluate the frame and address before constructing the exception.
            // The C++ unwinder already tracks the actual stack frames.
            if (s.args.size() == 3) add("(void)(", cpp::assigned(s.args[2].code), ");");
            if (s.args.size() > 1) add("throw PsException{", cpp::assigned(s.args[1].code), ",", object(s.args[0]), "};");
            else add("throw PsException(", object(s.args[0]), ");");
            break;
        case Op::Reraise: out += "throw;"; break;
        case Op::Goto: out += "goto " + s.target->symbol->cpp + ";"; break;
        case Op::Label:
            out += s.symbol->cpp + ":;";
            emit(s.parts[0]);
            break;
        case Op::Exit: case Op::Break: case Op::Continue:
            if (s.store) store(*s.store);
            transfer(s, s.op);
            break;
        }
    }
};

String write(const Statement& root, Routine* proc, Lines& lines, Trees* trees) {
    Writer writer{trees, {}, lines, !proc || (proc->result->kind == Kind::Void && !never_returns(proc))};
    // A forward goto cannot cross declarations in its own scope.
    if (none_of(root.parts, [](const Statement& s) { return s.op == Op::Declare; })) writer.inside(root);
    else {
        writer.out += "{";
        writer.inside(root);
        writer.out += "}";
    }
    lines = writer.lines;
    if (writer.label) writer.out += "ps_return:;";
    return std::move(writer.out);
}

} // namespace Ftl::Pascal::body
