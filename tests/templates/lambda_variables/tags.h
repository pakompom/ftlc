#pragma once
template<class T> int tick() { static int n; return ++n; }
inline constexpr auto shared = [] {};
constexpr auto local = [] {};
struct Tags { static inline constexpr auto member = [] {}; };
