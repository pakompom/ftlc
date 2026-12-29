// Each entry is called only after restoring its original function type.
// The indirect-call dispatcher must not try to construct Label from Pair.
struct Pair { int x, y; };
struct Label {
    int value;
    Label() = default;
    explicit Label(int n) : value(n) {}
};
Pair bounds(int n) { return {n, n + 1}; }
Label name(int n) { return Label(n + 2); }

using Entry = void (*)();
Entry slots[] = {(Entry)&bounds, (Entry)&name};

int main() {
    auto first = (decltype(&bounds))slots[0];
    auto second = (decltype(&name))slots[1];
    return first(10).y != 11 || second(40).value != 42;
}
