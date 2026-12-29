#include <pthread.h>

int read_value(void);
void write_value(int, int);
int replace_value(int, int);
double read_scale(void);
void write_scale(double);

static void* worker(void* p) {
    if (read_value() != -3 || read_scale() != 1.5) return p;
    if (replace_value(-50, 8) != -3) return p;
    write_scale(2.5);
    return read_value() == -42 && read_scale() == 2.5 ? 0 : p;
}

int main(void) {
    pthread_t t;
    void* failure;
    write_value(11, 6);
    write_scale(3.5);
    if (pthread_create(&t, 0, worker, &t)) return 1;
    if (pthread_join(t, &failure) || failure) return 2;
    return read_value() != 17 || read_scale() != 3.5;
}
