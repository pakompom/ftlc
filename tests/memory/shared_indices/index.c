// A shift shared by several word addresses can fold into all of them.
// A byte load sharing the same shift needs the actual byte offset.
__attribute__((noinline)) int words(int *a, int *b, int *c, unsigned i) {
    c[i] = a[i] + b[i];
    return c[i] + c[0];
}
__attribute__((noinline)) int mixed(int *a, int *b, char *bytes, unsigned i) {
    return a[i] + b[i] + bytes[4L*i];
}
int main(int argc, char **argv) {
    int a[] = {7, 11}, b[] = {13, 17}, c[] = {3, 0};
    char bytes[] = "12345";
    unsigned i = argc & 1;
    return words(a, b, c, i) != 31 || c[1] != 28 || mixed(a, b, bytes, i) != 28 + '5';
}
