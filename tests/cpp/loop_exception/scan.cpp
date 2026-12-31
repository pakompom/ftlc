struct Node { Node* next; int value; };

[[noreturn]] __attribute__((noinline)) void fail() { throw -9; }

__attribute__((noinline)) int check(int x) {
    if (x < 0) throw x;
    return x;
}

struct Span {
    int* data;
    int count;
    int at(int i) {
        if (unsigned(i) >= unsigned(count)) fail();
        return data[i];
    }
};

int adjust(int v) { return v > 5 && check(v - 6) ? check(v + 1) : check(v); }

extern "C" __attribute__((noinline)) int scan(Span* s, Node* p, int n) {
    int total = s->at(0);
    while (p && p->value < n) p = p->next;
    for (int i = 0; i < n; ++i) {
        int v = s->at(i);
        if (v || p) total += adjust(v);
    }
    return total + (p != nullptr);
}

extern "C" __attribute__((noinline)) int count(Span* s, int n) {
    int total = 0;
    for (int i = 0; i < n; ++i)
        if (s->at(i) > 3) ++total;
    return total;
}

int partial_sum(int limit) {
    int result = 0;
    struct Save {
        int& out;
        int total = 0;
        ~Save() { out = total; }
    };
    try {
        Save s{result};
        for (int i = 1; i <= 8; i += 2) {
            s.total += check(limit - i);
            s.total += check(limit - i - 1);
        }
    } catch (int) {}
    return result;
}

int main(int argc, char**) {
    if (partial_sum(8) != 28 || partial_sum(4) != 6 || partial_sum(5) != 10) return 6;
    int a[] = {2, 3, 7, -4};
    Span s{a, 4};
    Node last{nullptr, 4}, first{&last, 0};
    try {
        if (count(&s, argc + 3) != 1) return 5;
        if (scan(&s, &first, 3) != 16) return 1;
        scan(&s, &first, 4);
        return 2;
    } catch (int n) {
        if (n != -4) return 3;
    }
    try {
        s.count = 2;
        scan(&s, nullptr, 3);
        return 4;
    } catch (int n) {
        return n != -9;
    }
}
