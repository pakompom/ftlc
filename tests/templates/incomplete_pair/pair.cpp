#include <initializer_list>
#include <map>
#include <utility>

struct Value;
void declare(std::initializer_list<std::pair<int, Value>>);

static int alive;
struct Value {
    int n = 37;
    Value() { ++alive; }
    Value(const Value &v) : n(v.n) { ++alive; }
    ~Value() { --alive; }
};

int main() {
    {
        std::initializer_list<std::pair<int, Value>> list = {{}, {}};
        if (alive != 2 || list.begin()[1].second.n != 37) return 1;
    }
    if (alive) return 2;
    const int key = 5;
    const Value value;
    std::multimap<int, Value> m;
    auto i = m.insert(m.end(), {key, value});
    return i->first + i->second.n != 42;
}
