#include <cstdio>
#include <thread>
struct Last {
    Last() { printf("+3 "); }
    ~Last() { printf("-3 "); }
};
struct Item {
    int id;
    Item(int n) : id(n) {
        if (n < 0) throw n;
        printf("+%d ", n);
    }
    ~Item() {
        printf("-%d ", id);
        if (id == 2) { thread_local Last late; }
    }
};
void use(int n) {
    if (!n) return;
    thread_local Item first(1);
    thread_local Item second(n);
}
void work() {
    try { use(-2); } catch (int) { printf("retry "); }
    use(2);
    use(2);
}
int exercise() {
    std::thread skipped(use, 0);
    skipped.join();
    printf("empty ");
    std::thread t(work);
    t.join();
    printf("joined ");
    work();
    return 0;
}
