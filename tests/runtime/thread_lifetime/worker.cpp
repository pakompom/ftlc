#include "events.h"
#include <thread>
void work() {
    if (outside.n != 2 || shared.n != 1 || read_local() != 4 || read_local() != 4) puts("bad read");
}
struct Last { ~Last() { puts("static"); } } last;
int main() {
    for (int i = 0; i < 2; ++i) {
        std::thread t(work);
        t.join();
        printf("joined ");
    }
    thread_local Event local(4);
    return local.n != 4;
}
