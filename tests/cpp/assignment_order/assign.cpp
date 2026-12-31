#include <cstdio>

// The right operand of an assignment is evaluated first, so it can change
// which object the left operand names. This holds for operator= as well.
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
    for (Text& v : values) std::printf("%s ", v.data), v.data = "-";
    std::puts("");
    count = 0;
}

int main() {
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
}
