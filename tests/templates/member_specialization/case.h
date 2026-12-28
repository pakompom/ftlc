template<class T> struct Cell {
    T value;
    int read() const { return 7; }
    void operator=(const T&);
};
template<> int Cell<int>::read() const;
template<> void Cell<int>::operator=(const int&);
template<> inline int Cell<bool>::read() const { return 16; }

struct Convert {
    template<class T> T get() const { return T{}; }
};
template<> int Convert::get<int>() const;
template<> inline short Convert::get<short>() const { return 2; }
