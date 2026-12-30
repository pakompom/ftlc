static _Thread_local signed char value = -3;
static _Thread_local int delta;
static _Thread_local double scale = 1.5;

int read_value(void) { return value + delta; }
void write_value(int x, int d) { value = x; delta = d; }
int replace_value(int x, int d) {
    int old = value + delta;
    value = x;
    delta = d;
    return old;
}
double read_scale(void) { return scale; }
void write_scale(double x) { scale = x; }
