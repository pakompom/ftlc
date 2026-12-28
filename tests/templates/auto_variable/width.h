#pragma once
template<class T, class... I> inline constexpr auto width = [] {
    if constexpr (requires { T{I{}..., 0}; }) return width<T, I..., int>;
    else return sizeof...(I);
}();
struct Row { int slots[80]; };
static_assert(width<Row> == 80);
