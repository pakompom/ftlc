extern int slots[], read_slot(int), (*address(void))(int), *last(void);
static int (*volatile f)(int) = read_slot;
static int *volatile p = slots+2;
int main(void) {
    if (f != address() || &read_slot != f || last() != p || *p != 30) return 1;
    // The base address shared by a load and a store still needs a GOT load.
    slots[0] += 7;
    if (read_slot(0) != 17) return 2;
    slots[1] += 22;
    return f(1) != 42 || read_slot(1) != 42;
}
