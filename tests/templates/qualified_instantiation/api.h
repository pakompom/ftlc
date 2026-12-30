namespace math {
template<bool clear = false> int value(int n);
inline int reset() { return value<true>(42); }
template<class T> struct Box {
    T& value;
    Box(T&);
    ~Box();
    T twice() const;
};
}

template<int N> struct Count {};
template<class T> struct Tag {};
struct Scale {
    template<class T> static int width();
    template<class T> static int kind(T);
    template<class T> static int kind(T*);
    template<int N, int M = 9> int product();
    template<int N> int apply(const Count<N>&);
    template<template<class> class F, int N> int apply(Count<N>, int);
};
template<int N> int factor(int);
template<> int factor<3>(int);
