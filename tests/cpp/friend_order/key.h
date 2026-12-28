// Leave this header unguarded so each source parses the same definition.
struct Key {
    int value;
    inline friend bool operator==(Key a, Key b) { return a.value == b.value; }
    bool friend operator!=(Key a, Key b) { return !(a == b); }
};
