static int visits;

extern "C" __attribute__((noinline)) int walk(int node, int depth, int stop) {
    if (!depth) {
        ++visits;
        if (node == stop) throw node;
        return node;
    }
    int total = 0;
    for (int i = 0; i < 4; ++i)
        total += walk(node * 4 + i, depth - 1, stop);
    return total;
}

int main() {
    try {
        walk(0, 3, 37);
        return 1;
    } catch (int n) {
        if (n != 37 || visits != 38) return 2;
    }
    visits = 0;
    return walk(0, 3, -1) != 2016 || visits != 64;
}
