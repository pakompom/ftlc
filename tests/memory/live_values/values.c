// Keep 400 values live across a loop. The initial loads, updates and phis
// span multiple liveness batches. A skipped iteration needs the old values.
#define TEN(F, n) F(n##0) F(n##1) F(n##2) F(n##3) F(n##4) F(n##5) F(n##6) F(n##7) F(n##8) F(n##9)
#define HUNDRED(F, n) TEN(F, n##0) TEN(F, n##1) TEN(F, n##2) TEN(F, n##3) TEN(F, n##4) \
                      TEN(F, n##5) TEN(F, n##6) TEN(F, n##7) TEN(F, n##8) TEN(F, n##9)
#define EACH(F) HUNDRED(F, 1) HUNDRED(F, 2) HUNDRED(F, 3) HUNDRED(F, 4)

static volatile unsigned factors[] = {7, 0, 3, 5};
static volatile unsigned input[500];

__attribute__((noinline)) static unsigned mix(void) {
#define INIT(i) unsigned v##i = input[i];
    EACH(INIT)
    for (unsigned j = 0; j < 4; ++j) {
        unsigned x = factors[j];
        if (!x) continue;
#define STEP(i) v##i = (v##i * x) ^ i;
        EACH(STEP)
    }
#define ADD(i) + v##i
    return 0 EACH(ADD);
}

int main(void) {
    unsigned sum = 0;
    for (unsigned i = 100; i < 500; ++i) {
        input[i] = i + 1;
        unsigned v = ((i + 1) * 7) ^ i;
        v = (v * 3) ^ i;
        sum += (v * 5) ^ i;
    }
    return mix() != sum;
}
