__attribute__((noinline)) void columns(int *restrict dst, const int *restrict src, int width, int height) {
    for (long k = 0; k < width; ++k) {
        int sum = 0;
        for (int j = 0; j < height; ++j) sum += src[13*j + k];
        // Both the increment and the loop condition also contribute to the result.
        dst[k] = sum + (int)(k + 1) + (k + 1 < width);
    }
}

int main(void) {
    int src[13*16], dst[13];
    for (int i = 0; i < 13*16; ++i) src[i] = i;
    volatile int rows = 16;
    for (int width = 12; width <= 13; ++width) {
        columns(dst, src, width, rows);
        for (int k = 0; k < width; ++k) {
            int sum = 13*120 + 16*k;
            if (dst[k] != sum + k + 1 + (k + 1 < width)) return 1;
        }
    }
    return 0;
}
