// Leave this header unguarded so each source parses the same definition.
struct Key {
    Key(int v) : value(v) {}
private:
    int value;
    inline friend bool operator==(Key a, Key b) { return a.value == b.value; }
    bool friend operator!=(Key a, Key b) { return !(a == b); }
};
struct Derived : Key { Derived(int v) : Key(v) {} };
struct Other {
    Other(int v) : value(v) {}
private:
    int value;
    friend bool operator==(Other a, Other b) { return a.value == b.value; }
};
