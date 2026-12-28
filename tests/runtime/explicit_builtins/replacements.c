float fmaf(float a, float b, float c) { return 11; }
float sqrtf(float x) { return 12; }
float fabsf(float x) { return 13; }
float floorf(float x) { return 14; }

void *memcpy(void *d, const void *s, unsigned long n) {
    if (n) *(unsigned char *)d = 15;
    return d;
}
void *memset(void *d, int v, unsigned long n) {
    if (n) *(unsigned char *)d = 16;
    return d;
}
