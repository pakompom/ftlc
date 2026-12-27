#include <cstdio>
#include <cstdlib>
#include <list>
#include <vector>
alignas(64) unsigned char pool[65536];
int foreign;
int* watcher;
int owned(void* p) { return (unsigned long)p - (unsigned long)pool < sizeof(pool); }
__attribute__((noinline)) int grow(int* p, std::vector<double>& v) {
    int before = *p;
    v.push_back(173);
    return *p - before;
}
int main() {
    int node, block;
    {
        std::list<int> values;
        values.push_back(42);
        node = owned(&values.front());
        int* p = (int*)std::calloc(4, sizeof(int));
        if (p && p[3]) return 1;
        block = owned(p);
        std::free(p);
        // A request beyond the heap's alignment may fail, but a successful
        // result must still belong to the allocator that receives free.
        void* wide = std::aligned_alloc(64, 64);
        if (wide && ((unsigned long)wide & 63)) return 3;
        std::free(wide);
    }
    // The allocator can modify data unrelated to the vector header.
    int value = 9;
    std::vector<double> v;
    watcher = &value;
    int changed = grow(&value, v);
    watcher = nullptr;
    if (changed != value - 9) return 2;
    std::printf("%d %d %d %d", node, block, foreign, changed);
}
