#include "api.h"

template<bool clear> int math::value(int n) { return clear ? 0 : n; }
template int math::value<true>(int);
template int math::value<false>(int);

// Only the client uses these members. Each instantiation must survive
// even when the class as a whole is never explicitly instantiated.
namespace {
template<class T> T doubled(T x) { return x + x; }
}
template<class T> math::Box<T>::Box(T& x) : value(x) { ++x; }
template<class T> math::Box<T>::~Box() { --value; }
template<class T> T math::Box<T>::twice() const { return doubled<T>(value); }
template math::Box<int>::Box(int&);
template math::Box<int>::~Box();
template int math::Box<int>::twice() const;

template<int N, int M> int Scale::product() { return N * M; }
template int Scale::product<2>();
template<int N> int Scale::apply(const Count<N>&) { return N; }
template<template<class> class F, int N> int Scale::apply(Count<N>, int x) { return N * x; }
template int Scale::apply(const Count<3>&);
// The first argument selects the overload, the second is deduced.
template int Scale::apply<Tag>(Count<3>, int);

// An explicit instantiation can precede its definition in the same file.
template int Scale::width<int>();
template<class T> int Scale::width() { return sizeof(T); }
template<class T> int Scale::kind(T*) { return 7; }
template int Scale::kind(int*);
template<> int factor<3>(int x) { return 3 * x; }
