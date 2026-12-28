extern int builds, drops;
struct Temp {
    Temp(int x) : value(x) { ++builds; }
    ~Temp() { ++drops; }
    int value;
};
inline int read(const Temp& t) { return t.value; }
struct Shared {
    static inline int value = read(Temp(42));
};
