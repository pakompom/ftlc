#include <new>

// A base that needs cleanup makes the implicit constructor run out of line.
struct Base { ~Base() {} };
struct Record : Base {
    int tag = 42;
    unsigned char data[65536] = {};
};

int main() {
    alignas(Record) static unsigned char storage[sizeof(Record)];
    for (auto& byte : storage) byte = 17;
    Record* p = new (storage) Record;
    if (p->tag != 42) return 1;
    for (auto byte : p->data)
        if (byte) return 2;
    p->~Record();
}
