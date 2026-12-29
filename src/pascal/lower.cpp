// MIT License, see LICENSE
#include "pascal/body.h"

namespace Ftl::Pascal::body {

// This pass emits the already-bound statement tree. It never consults a
// spelling table or advances a Pascal token stream.
struct Writer {
    String out;
    const String* file = nullptr; // of the last line marker

    const String& preparation(const Statement& s, usize i = 0) {
        static const String empty;
        return i < s.preparations.size() ? s.preparations[i] : empty;
    }

    void store(const Assignment& a) {
        if (a.kind == Assignment::Setter) out += a.value.code + ";\n";
        else if (a.kind == Assignment::AddressFirst)
            out += "{" + a.prefix + "auto* ps_dst=&(" + a.place.target() + ");*ps_dst=" + a.value.code + ";}\n";
        else out += a.place.target() + " = " + a.value.code + ";\n";
    }

    void transfer(const Statement& from, Op op) {
        for (auto* child = &from; child->parent; child = child->parent) {
            const Statement& s = *child->parent;
            if (s.loop() && op != Op::Exit) break;
            if (!s.protected_block() || child != &s.parts[0]) continue;
            out += "{" + s.temp + "=" + std::to_string(transfer_bit(op)) + ";goto " + s.temp + "_done;}\n";
            return;
        }
        if (op == Op::Exit) out += "goto ps_return;\n";
        else out += op == Op::Break ? "break;\n" : "continue;\n";
    }

    void protected_block(const Statement& s) {
        const String& name = s.temp;
        bool cleanup = s.op == Op::Finally;
        out += "{\n";
        if (s.transfers) out += "int " + name + "=0;\n";
        if (cleanup) out += "std::exception_ptr ps_pending; PsException* ps_active=nullptr;\n";
        out += "try{\n";
        emit(s.parts[0]);
        out += "}catch(PsException& ps_ex){\n";
        if (cleanup) {
            // Pin the exception while running the same finally block on
            // normal completion, nonlocal transfers and exceptional exits.
            out += "ps_active=&ps_ex;ps_pending=std::current_exception();\n"
                   "}catch(...){ps_pending=std::current_exception();}\n";
        } else {
            out += "PsExceptionScope ps_handler(&ps_ex);\n";
            for (usize i = 1; i < s.parts.size(); ++i) {
                const auto& handler = s.parts[i];
                if (handler.match) out += "if(ps_is(ps_ex.object," + handler.match->class_table() + "))";
                out += "{\n";
                if (handler.symbol) {
                    const String& type = handler.match->cpp;
                    if (handler.symbol->boxed) out += handler.symbol->box_reference() + handler.symbol->cpp;
                    else out += type + " " + handler.symbol->cpp;
                    out += "=(" + type + ")ps_ex.object;\n";
                }
                emit(handler);
                out += handler.match ? "}else " : "}\n";
            }
            if (s.parts.back().match) out += "{throw;}\n";
            out += "}\n";
        }
        if (s.transfers) out += name + "_done:;\n";
        if (cleanup) {
            out += "PsExceptionScope ps_handler(ps_active);\n";
            emit(s.parts[1]);
            out += "if(ps_pending)std::rethrow_exception(ps_pending);\n";
        }
        for (auto op : {Op::Exit, Op::Break, Op::Continue}) {
            if (!(s.transfers & transfer_bit(op))) continue;
            out += "if(" + name + "==" + std::to_string(transfer_bit(op)) + "){";
            transfer(s, op);
            out += "}\n";
        }
        out += "}\n";
    }

    void counted(const Statement& s) {
        // Evaluate both bounds once. Unsigned arithmetic keeps a single
        // back edge for Continue even at the ends of the ordinal range.
        const Expr& var = s.args[0];
        auto* t = var.type;
        String bound = t->kind == Kind::Char && !t->wide ? "unsigned char" : t->cpp;
        String u = t->bytes > 4 ? "uint64_t" : "uint32_t";
        String step = s.down ? "-1" : "+1";
        out += "{" + bound + " ps_lo=" + s.args[1].code + ";" + bound + " ps_hi=" + s.args[2].code
            + ";if(ps_lo" + (s.down ? ">=" : "<=") + "ps_hi){auto& ps_i=" + var.target() + ";"
            + u + " ps_next=(" + u + ")ps_lo;do{ps_i=(" + t->cpp + ")ps_next;\n";
        emit(s.parts[0]);
        out += "}while((ps_next=(" + u + ")(" + bound + ")ps_i" + step + ")!=(" + u + ")ps_hi" + step + ");}}\n";
    }

    void elements(const Statement& s) {
        const Expr& values = s.args[0];
        auto* t = values.type;
        const String& seq = s.temp;
        out += "{" + preparation(s);
        out += values.lvalue && (t->kind == Kind::Array || t->kind == Kind::Record) ? "auto& " : "auto ";
        out += seq + "=" + values.code + ";\n";
        if (s.op == Op::Enumerator) {
            String iter = seq + "_iter";
            out += "auto " + iter + "=" + s.args[1].code + ";\n";
            if (s.args[1].type->kind == Kind::Class)
                out += "struct ps_guard{PsObject* p;~ps_guard(){ps_free(p);}} ps_owner{(PsObject*)" + iter + "};\n";
            out += "while(" + s.args[2].code + "){\n";
        } else {
            String i = seq + "_i";
            if (t->kind == Kind::Set)
                out += "for(int " + i + "=" + std::to_string(t->low) + ";" + i + "<=" + std::to_string(t->high)
                    + ";++" + i + ")if(" + seq + ".has(" + i + ")){\n";
            else out += "for(long long " + i + "=0;" + i + "<" + seq + ".size();++" + i + "){\n"
                      + "auto&& " + seq + "_item=" + seq + "[" + i + "];\n";
        }
        if (s.store) store(*s.store);
        emit(s.parts[0]);
        out += "}}\n";
    }

    void emit(const Statement& s) {
        if (s.at && s.at->file) {
            if (!out.empty() && out.back() != '\n') out += '\n';
            out += "#line " + std::to_string(s.at->line);
            if (file != s.at->file) out += " " + quoted(*s.at->file);
            file = s.at->file;
            out += '\n';
        }
        switch (s.op) {
        case Op::Empty: out += ";\n"; break;
        case Op::List: case Op::Arm: case Op::Block: case Op::Handler:
            if (s.op == Op::Block) out += "{\n";
            for (auto& child : s.parts) emit(child);
            if (s.op == Op::Block) out += "}\n";
            break;
        case Op::Store: store(*s.store); break;
        case Op::Update:
            out += "{" + preparation(s) + "auto& " + s.temp + "=" + s.args[0].target() + ";";
            store(*s.store);
            out += "}\n";
            break;
        case Op::Call:
            out += s.args[0].code + ";\n";
            break;
        case Op::If: case Op::While:
            out += s.op == Op::If ? "if(" : "while(";
            out += s.args[0].code + "){\n";
            emit(s.parts[0]);
            if (s.parts.size() > 1) {
                out += "}else{\n";
                emit(s.parts[1]);
            }
            out += "}\n";
            break;
        case Op::Repeat:
            out += "do{\n";
            emit(s.parts[0]);
            out += "}while(!(" + s.args[0].code + "));\n";
            break;
        case Op::Counted: counted(s); break;
        case Op::Elements: case Op::Enumerator: elements(s); break;
        case Op::With:
            out += "{\n";
            for (usize i = 0; i < s.args.size(); ++i) {
                const auto& arg = s.args[i];
                out += preparation(s, i);
                // A record aliases its storage. A class receiver keeps
                // the pointer it had on entry across later assignments.
                out += arg.lvalue && arg.type->kind == Kind::Record ? "auto& " : "auto ";
                out += s.temp + "_" + std::to_string(i) + "=" + arg.code + ";\n";
            }
            emit(s.parts[0]);
            out += "}\n";
            break;
        case Op::Case:
            // No switch here. Break must still target the enclosing loop.
            out += "{" + CaseLabels::capture(s.temp, s.args[0]);
            for (auto& arm : s.parts) {
                if (&arm != &s.parts[0]) out += "else ";
                if (arm.op == Op::Arm) out += "if(" + CaseLabels::test(s.temp, arm.args) + ")";
                out += "{\n";
                emit(arm);
                out += "}\n";
            }
            out += "}\n";
            break;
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
            out += "\n";
            if (s.store) store(*s.store);
            break;
        case Op::Raise: out += "throw PsException((PsObject*)(" + s.args[0].code + "));\n"; break;
        case Op::Reraise: out += "throw;\n"; break;
        case Op::Goto: out += "goto " + s.target->symbol->cpp + ";\n"; break;
        case Op::Label:
            out += s.symbol->cpp + ":;\n";
            emit(s.parts[0]);
            break;
        case Op::Exit: case Op::Break: case Op::Continue:
            if (s.store) store(*s.store);
            transfer(s, s.op);
            break;
        }
    }
};

String lower(const Statement& root) {
    Writer writer;
    writer.emit(root);
    return std::move(writer.out);
}

} // namespace Ftl::Pascal::body
