typedef int i4 __attribute__((vector_size(16)));

// AArch64 has no packed integer divide. Keep the four independent
// recurrence values in registers when the frontend expands this per lane.
__attribute__((noinline)) void divide(i4 *value, const i4 *by, int n) {
    i4 v = *value;
    for (int i = 0; i < n; ++i) v /= *by;
    *value = v;
}

int main(int argc, char **argv) {
    i4 v = {4096, -81, 24, 10}, by = {8, 3, -2, 1};
    divide(&v, &by, 2 + argc);
    return v[0] != 8 || v[1] != -3 || v[2] != -3 || v[3] != 10;
}
