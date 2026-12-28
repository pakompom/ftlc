#pragma once
namespace {
struct Tag {};
int local;
template<class T> static T convert(double v) { return T(v); }
}
template<class T> int tick() { static int n; return ++n; }
