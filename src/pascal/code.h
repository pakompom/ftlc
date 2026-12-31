// MIT License, see LICENSE
#pragma once

#include "support/common.h"

namespace Ftl::Pascal {

// C++ operator precedence, loosest first.
enum class Level : u8 {
    Loose, Assign, LogOr, LogAnd, BitOr, BitXor, BitAnd, Equal, Relation, Shift, Sum, Product, Unary, Primary
};

// The text of a C++ expression and the precedence of its outermost operator.
// There is no conversion to String. Each use states what surrounds the text,
// so only operands that need parentheses get them.
struct Code {
    String text;
    u32 cast = 0;   // length of an outer cast that initializing the same type repeats
    Level level = Level::Primary;
    bool enclosed = false; // only that cast needs the parentheses around its operand
    bool sequence = false; // a statement expression can also be emitted as a block

    Code() = default;
    Code(String s, Level l) : text(std::move(s)), level(l) {}
    Code(String s);
    Code(const char* s) : Code(String(s)) {}

    bool empty() const { return text.empty(); }
    void clear() { *this = Code(); }
    bool operator==(StringView x) const { return StringView(text) == x; }

    String at(Level least) const { return level >= least ? text : "(" + text + ")"; }
    String primary() const { return at(Level::Primary); } // before . -> [ (
    String unary() const { return at(Level::Unary); }     // after a cast or prefix operator
    // Initializer, right side of an assignment or argument for an object of
    // exactly the expression's type.
    String assigned() const;
};

namespace cpp {

inline bool name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

inline Code call(String s) { return {std::move(s), Level::Primary}; }
// Set implicit if C++ would convert the operand to this type by itself.
Code cast(StringView type, const Code& x, bool implicit = false);
Code prefix(char op, const Code& x);
Code infix(const Code& x, StringView op, const Code& y);
// Statement expression that evaluates prefix before x.
Code sequence(const String& prefix, const Code& x);
Code deref(const Code& x);
Code address(const Code& x);
String field(const Code& x, bool pointer); // text up to the field name

} // namespace cpp

} // namespace Ftl::Pascal
