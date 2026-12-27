extern int slots[], read_slot(int), (*address(void))(int), *last(void);
static int (*volatile f)(int) = read_slot;
static int *volatile p = slots+2;
int main(void) {
    if (f != address() || &read_slot != f || last() != p || *p != 30) return 1;
    slots[1] += 22;
    return f(1) != 42 || read_slot(1) != 42;
}
