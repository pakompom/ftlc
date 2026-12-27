struct Server { int n; };
int counter = 9;
static struct Server value;
struct Server* fetch(int v) { value.n = v + 7; return &value; }
