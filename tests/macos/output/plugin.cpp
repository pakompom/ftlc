#include <stdlib.h>

struct Pair { double x, y; };
extern "C" int initial();
static int ready;
static int *events;

struct Life {
    Life() { ready = initial(); }
    ~Life() { if (events) *events = *events * 10 + 3; }
};
static Life life;
static void finish() { *events = *events * 10 + 2; }

struct Local {
    int calls = 0;
    ~Local() { *events = *events * 10 + 1; }
};
static thread_local Local local;

extern "C" {
    // The visibility of a prototype carries through to the definition.
    __attribute__((visibility("default"))) Pair adjust(Pair, int (*)(int), int *);
    __attribute__((visibility("default"))) extern int bias;
    int bias = 4;
    Pair adjust(Pair p, int (*step)(int), int *out) {
        if (!events) {
            events = out;
            atexit(finish);
        }
        return {p.x + step(ready), p.y + bias + local.calls++};
    }
}
