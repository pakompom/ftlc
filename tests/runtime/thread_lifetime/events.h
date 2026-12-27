#include <cstdio>
struct Event {
    int n;
    Event(int id) : n(id) { printf("+%d ", n); }
    ~Event() { printf("-%d ", n); }
};
inline thread_local Event shared(1);
extern thread_local Event outside;
int read_local();
