// MIT License, see LICENSE
#include "pascal/code.h"

namespace Ftl::Pascal {

// Structured emitters set their own precedence. For unannotated text only
// assume simple names and decimal literals bind tightly. A complex fragment
// needs parentheses when nested, never another pass over its C++ syntax.
Code::Code(String s) : text(std::move(s)) {
    if (!std::all_of(text.begin(), text.end(), cpp::name_char)) level = Level::Loose;
}

String Code::assigned() const {
    if (!cast) return text;
    return enclosed ? text.substr(cast + 1, text.size() - cast - 2) : text.substr(cast);
}

namespace cpp {

Code cast(StringView type, const Code& x, bool implicit) {
    String open = "(" + String(type) + ")";
    if (x.level == Level::Unary && x.text.starts_with(open)) return x;
    Code out(open + x.unary(), Level::Unary);
    if (implicit) {
        out.cast = u32(open.size());
        // A comma or an unknown shape keeps its parentheses in an argument.
        out.enclosed = x.level > Level::Assign && x.level < Level::Unary;
    }
    return out;
}

// Keep "- -x", "& &x" and "/ *x" from joining into another token.
static bool joins(char a, char b) { return (a == b && (a == '-' || a == '+' || a == '&')) || (a == '/' && b == '*'); }

Code prefix(char op, const Code& x) {
    String operand = x.unary();
    return {String(1, op) + (joins(op, operand[0]) ? " " : "") + operand, Level::Unary};
}

static Level precedence(StringView op) {
    switch (op[0]) {
        case '*': case '/': case '%': return Level::Product;
        case '+': case '-': return Level::Sum;
        case '<': case '>': return op == "<<" || op == ">>" ? Level::Shift : Level::Relation;
        case '=': case '!': return Level::Equal;
        case '&': return op == "&&" ? Level::LogAnd : Level::BitAnd;
        case '^': return Level::BitXor;
        default: return op == "||" ? Level::LogOr : Level::BitOr;
    }
}

Code infix(const Code& x, StringView op, const Code& y) {
    Level level = precedence(op);
    String left = x.at(level), right = y.at(Level(u8(level) + 1));
    return {left + String(op) + (joins(op.back(), right[0]) ? " " : "") + right, level};
}

Code sequence(const String& prefix, const Code& x) {
    Code out = call("({" + prefix + x.text + ";})");
    out.sequence = true;
    return out;
}

Code deref(const Code& x) {
    if (x.level == Level::Unary && x.text.starts_with("&")) return x.text.substr(1);
    return prefix('*', x);
}

Code address(const Code& x) {
    if (x.text == "(*ps_self)") return "ps_self";
    if (x.level == Level::Unary && x.text.starts_with("*")) return x.text.substr(1);
    return prefix('&', x);
}

String field(const Code& x, bool pointer) {
    if (pointer) return x.primary() + "->";
    if (x.text == "(*ps_self)" || (x.level == Level::Unary && x.text.starts_with("*")))
        return address(x).primary() + "->";
    return x.primary() + ".";
}

} // namespace cpp

} // namespace Ftl::Pascal
