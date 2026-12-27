// All six arguments designate the same function and therefore share
// a single specialization and local static, even via a constexpr load.
constexpr int inc(int x) { return x + 1; }
constexpr auto alias = &inc;
constexpr auto select() { return alias; }
constexpr int (*table[])(int) = { inc };
template<auto F = select()> int call() { static int n; return ++n + F(40); }
int main() {
    return call<inc>() != 42 || call<&inc>() != 43 || call<alias>() != 44
        || call<select()>() != 45 || call<table[0]>() != 46 || call<>() != 47;
}
