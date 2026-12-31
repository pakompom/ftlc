// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

// Resolve deferred $IF directives in source order using declarations visible at each directive.

namespace conditionals {

struct Operands : ConditionOperands {
    Parser& p;
    explicit Operands(Parser& p) : p(p) {}
    bool declared(const String& name) override {
        for (Scope* s = p.scope; s; s = s->parent)
            if (s->lookup(name, p.binding_limit)) return true;
        // Intrinsics acquire symbols lazily on the first call.
        return builtin_facts(name) != nullptr;
    }
    i64 value(Vec<Token> expression) override {
        // Preserve token addresses for symbols created during evaluation.
        auto& tokens = p.c.condition_operands.emplace_back(std::move(expression));
        Parser parser(p.c, p.scope, tokens.data(), &tokens.back());
        parser.binding_limit = p.binding_limit;
        Expr value = parser.expression();
        if (!parser.done() || !value.constant) error(tokens.front(), "expected a constant in $IF");
        return value.value;
    }
};

static const Conditional& get(const Token& t) { return *static_cast<const Conditional*>(t.word); }

// Skip nested conditionals to find the next branch or end directive.
static usize next_part(const Vec<Token>& tokens, usize start) {
    int depth = 0;
    for (usize i = start + 1;; ++i) {
        if (tokens[i].kind != TK::Directive) continue;
        auto part = get(tokens[i]).part;
        if (part == Conditional::If) ++depth;
        else if (part > Conditional::End) continue;
        else if (!depth) return i;
        else if (part == Conditional::End) --depth;
    }
}

} // namespace conditionals

// Move active tokens until another condition needs parser context.
// The supplied operands apply only to the current conditional.
void Parser::advance(ConditionOperands* operands) {
    auto& unit = *c.active_module;
    auto& [rest, next, filled, choosing, symbols] = *unit.undecided;
    // Declarations store token pointers. Fill the preallocated buffer in place
    // and pad unused slots with end tokens.
    unit.tokens[filled] = unit.tokens.back();
    while (next < rest.size()) {
        Token& t = rest[next];
        if (t.kind != TK::Directive) {
            unit.tokens[filled++] = std::move(t);
            ++next;
            continue;
        }
        const Conditional& entry = conditionals::get(t);
        choosing |= entry.part == Conditional::If;
        if (choosing) {
            if (entry.part != Conditional::Else && entry.part != Conditional::End) {
                auto answer = evaluate(t, entry.condition, symbols, operands);
                if (!answer) {
                    unit.tokens[filled] = t;
                    return;
                }
                if (!*answer) {
                    next = conditionals::next_part(rest, next);
                    continue;
                }
            }
            choosing = false;
            operands = nullptr;
            ++next;
            continue;
        }
        switch (entry.part) {
        case Conditional::If: break;
        case Conditional::ElseIf:
        case Conditional::Else: // skip remaining branches
            while (conditionals::get(rest[next]).part != Conditional::End) next = conditionals::next_part(rest, next);
            break;
        case Conditional::End: break;
        case Conditional::Define: symbols[entry.spelling] = entry.value; break;
        case Conditional::Undefine: symbols.erase(entry.spelling); break;
        case Conditional::Resources: c.resources.insert(c.resources.end(), entry.resources.begin(), entry.resources.end()); break;
        case Conditional::LinkLib:
        case Conditional::LinkFramework: c.libraries.push_back({entry.spelling, entry.part == Conditional::LinkFramework}); break;
        case Conditional::Warning: warn_at(Warn::Cpp, t, entry.spelling); break;
        case Conditional::Failure: error(t, entry.spelling);
        }
        ++next;
    }
    unit.undecided.reset();
}

void Parser::decide(At directive) {
    auto& unit = *c.active_module;
    if (!unit.undecided || directive != &unit.tokens[unit.undecided->filled])
        error(*directive, "a conditional that depends on declarations cannot be used here");
    conditionals::Operands operands(*this);
    advance(&operands);
}

void Parser::settle() {
    if (!c.active_module || !c.active_module->undecided) return;
    for (At p = pos; p != end && p->kind != TK::End;) {
        if (p->kind == TK::Directive) decide(p);
        else if (p != pos && p->kind == TK::Symbol && p->text() == ";") return;
        else ++p;
    }
}

} // namespace Ftl::Pascal
