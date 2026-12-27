template<class T> struct Field {
    T& value;
    Field(T& x) : value(x) {}
};
int pick(const Field<int>& b) { return ++b.value; }
int pick(const Field<float>& b) { return int(b.value); }
int pick(...) { return -1; }
struct ReadOnly { ReadOnly(const int&) {} };
int read(ReadOnly) { return 1; }
int read(...) { return 0; }
// An enum also brings user-defined operators into consideration.
// The built-in shift must survive the same failed constructor probe.
enum Shift { one = 1 };
template<class T> unsigned operator<<(Field<int>, T) { return 0; }
int main() {
    int i = 3;
    float x = 5;
    unsigned n = 6;
    if ((n << one) != 12) return 1;
    // Conversion to int creates a temporary. Only the const reference
    // may bind it, even when the constructor is one step inside a call.
    return pick(i) != 4 || i != 4 || pick(x) != 5 || pick(1.0) != -1 || !read(x);
}
