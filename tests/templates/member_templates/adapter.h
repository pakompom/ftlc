template<auto F> struct Adapter;
template<class R, class T, class... A, R (T::*F)(A...)>
struct Adapter<F> {
    static R bind(T* p, A... args) {
        static int calls;
        return (p->*F)(args...) + ++calls;
    }
};
template<auto F, class T> int make(T* p) { return Adapter<F>::bind(p, 7); }
struct Widget {
    int n = 34;
    int plus(int i) { return n + i; }
    int minus(double i) { return n - 2 * i; }
    int minus(int i) { return n - i; }
};
