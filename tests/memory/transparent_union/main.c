typedef union { int *i; long *l; } Object __attribute__((__transparent_union__));
union __attribute__((transparent_union)) Tagged { int *i; char *c; };

static long load(Object p) { return p.l ? *p.l : -1; }
static char read_byte(union Tagged p) { return *p.c; }

int main(void) {
    long value = 5;
    char c = 'a';
    return load(&value) != 5 || load(0) != -1 || read_byte(&c) != 'a';
}
