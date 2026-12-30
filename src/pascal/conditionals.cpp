// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

// $IF directives that depend on declarations. The tokens of a unit keep every
// branch. The parser removes the others when it is about to read them, so the
// condition sees exactly what the program declared before it.

namespace conditionals {

struct Operands : ConditionOperands {
    Parser& p;
    explicit Operands(Parser& p) : p(p) {}
    bool declared(const String& name) override {
        for (Scope* s = p.scope; s; s = s->parent)
            if (s->lookup(name, p.binding_limit)) return true;
        return false;
    }
    i64 value(Vec<Token> expression) override {
        // Symbols can refer to these tokens later.
        auto& tokens = p.c.condition_operands.emplace_back(std::move(expression));
        Parser parser(p.c, p.scope, tokens.data(), &tokens.back());
        parser.binding_limit = p.binding_limit;
        Expr value = parser.expression();
        if (!parser.done() || !value.constant) error(tokens.front(), "expected a constant in $IF");
        return value.value;
    }
};

static const Conditional& get(const Token& t) { return *static_cast<const Conditional*>(t.word); }

// The next part of the conditional that has one at `start`, past nested ones.
static usize next_part(const Vec<Token>& tokens, usize start) {
    int depth = 0;
    for (usize i = start + 1;; ++i) {
        if (tokens[i].kind != TK::Directive) continue;
        auto part = get(tokens[i]).part;
        if (part == Conditional::If) ++depth;
        else if (part == Conditional::Message) continue;
        else if (!depth) return i;
        else if (part == Conditional::End) --depth;
    }
}

} // namespace conditionals

void Parser::decide(At directive) {
    using conditionals::get;
    auto& unit = *c.active_module;
    Vec<Token>& tokens = unit.tokens;
    if (directive < tokens.data() || directive >= tokens.data() + tokens.size())
        error(*directive, "a conditional that depends on declarations cannot be used here");
    if (get(*directive).part == Conditional::Message) error(*directive, directive->spelling());
    const usize first = directive - tokens.data();
    usize chosen = 0, chosen_end = 0, last = first;
    conditionals::Operands operands(*this);
    while (get(tokens[last]).part != Conditional::End) {
        usize start = last;
        const Conditional& entry = get(tokens[start]);
        last = conditionals::next_part(tokens, start);
        if (!chosen && (entry.part == Conditional::Else || evaluate(tokens[start], entry.condition, operands)))
            chosen = start + 1, chosen_end = last;
    }
    // Earlier tokens keep their addresses, since declarations refer to them.
    usize to = first;
    for (usize i = first; i <= last; ++i) {
        if (i >= chosen && i < chosen_end) tokens[to++] = std::move(tokens[i]);
        else unit.undecided -= tokens[i].kind == TK::Directive;
    }
    auto rest = std::move(tokens.begin() + last + 1, tokens.end(), tokens.begin() + to);
    for (; rest != tokens.end(); ++rest) {
        rest->word = &end_word;
        rest->kind = TK::End;
    }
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
