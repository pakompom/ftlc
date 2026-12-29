#include <initializer_list>
#include <map>
#include <utility>

struct Value;
void declare(std::initializer_list<std::pair<int, Value>>);
struct Count {
    Count(std::initializer_list<std::pair<short, Value>>);
    int n;
};

static int alive;
struct Value {
    int n = 37;
    Value() { ++alive; }
    Value(const Value &v) : n(v.n) { ++alive; }
    ~Value() { --alive; }
};

// Inspect only the length so element completion depends on overload
// resolution, not on a member access inside the constructor.
Count::Count(std::initializer_list<std::pair<short, Value>> l) : n(l.size()) {}

int main() {
    {
        std::initializer_list<std::pair<int, Value>> list = {{}, {}};
        if (alive != 2 || list.begin()[1].second.n != 37) return 1;
    }
    if (alive) return 2;
    const int key = 5;
    const Value value;
    Count count{{1, value}, {2, value}, {3, value}};
    if (count.n != 3 || alive != 1) return 3;
    std::multimap<int, Value> m;
    auto i = m.insert(m.end(), {key, value});
    return i->first + i->second.n != 42;
}
