#pragma once
#ifdef EXTRA
struct Extra {};
#endif
template<class T> struct Guard {
    T* p;
    explicit Guard(T* p) : p(p) {}
};
