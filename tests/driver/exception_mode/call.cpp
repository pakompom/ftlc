extern int calls;
int value();
struct Guard { ~Guard() { ++calls; } };
int run() {
    Guard guard;
    return value();
}
