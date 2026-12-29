#pragma once
#ifdef EXTRA
struct Extra {};
#endif
template<class T> struct Guard {
    T* p;
    explicit Guard(T* p) : p(p) {}
};
template<class F> struct OnExit {
    F action;
    ~OnExit() { action(); }
};
template<class F> OnExit(F) -> OnExit<F>;
