// Check unaligned tails, including a partial chunk after the loop.
// Keep both original pointers and a runtime value live across the copy.
template<int N> struct Bytes { unsigned char data[N]; };
template<int N> struct Box { unsigned char left; Bytes<N> bytes; unsigned char right; };
template<int N> __attribute__((noinline)) int copy(Bytes<N>* d, const Bytes<N>* s, int k) {
    *d = *s;
    return d->data[k] + s->data[k] + k;
}
template<int N> bool ok(int k) {
    Box<N> d, s;
    d.left = 77;
    d.right = 99;
    for (int i = 0; i < N; ++i) s.bytes.data[i] = i + k;
    int result = copy(&d.bytes, &s.bytes, k);
    for (int i = 0; i < N; ++i) if (d.bytes.data[i] != (unsigned char)(i + k)) return false;
    return result == 5 * k && d.left == 77 && d.right == 99;
}
int main(int argc, char **) {
    int k = argc & 1;
    return !(ok<3>(k) && ok<7>(k) && ok<15>(k) && ok<19>(k) && ok<31>(k) && ok<33>(k) &&
             ok<127>(k) && ok<128>(k) && ok<129>(k) && ok<159>(k) && ok<512>(k));
}
