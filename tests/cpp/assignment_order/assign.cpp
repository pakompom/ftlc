#include <cstdio>
#include <string>

// The right operand can change which object receives the assignment.
struct Cell {
    int value;
    constexpr Cell& operator=(int x) { value = x; return *this; }
};
constexpr int update() {
    Cell cells[2] = {};
    int i = 0;
    cells[i] = ++i;
    return cells[1].value;
}
static_assert(update() == 1);

struct Text {
    const char* data = "-";
    Text() {}
    Text(const char* s) : data(s) {}
    Text(const Text& o) : data(o.data) {}
    Text(Text&& o) : data(o.data) { o.data = "moved"; }
    Text& operator=(const Text& o) { data = o.data; return *this; }
    Text& operator=(Text&& o) { data = o.data; return *this; }
    ~Text() { data = nullptr; }
};
struct Row { Text text; int number; };
struct Pair { Text items[2]; };

int count;
Text values[4];
Text* target = values;

Row row() { ++count; return {"row", count}; }
Text& at(int i) { std::printf("%d ", i); return values[i]; }
Text first(const Pair& p) { return p.items[0]; }

void show() {
    std::printf("%s %s %s %s\n", values[0].data, values[1].data, values[2].data, values[3].data);
    for (Text& v : values) v.data = "-";
    count = 0;
}

std::string value;
std::string& str() { ++count; return value; }
char next() { return 'a' + count++; }

int main() {
    if (update() != 1) return 1;
    int a[2] = {}, i = 0;
    a[i] += {++i};
    if (a[1] != 1) return 2;
    Row rows[2] = {{"first", 10}, {"second", 20}}, copy;
    i = 0;
    (++i, copy) = rows[i];
    if (copy.number != 10 || i != 1) return 3;
    values[count] = row().text; show();
    values[count] = Text(row().text); show();
    values[count] = first(Pair{{"pair", row().text}}); show();
    at(count) = Text(row().text); show();
    *target = Text((target = values + 2, Text("comma"))); show();
    str() = {next(), next()};
    str() += {next(), next()};
    std::puts(value.c_str());
}
