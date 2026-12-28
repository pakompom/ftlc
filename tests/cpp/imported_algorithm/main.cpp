#include "copy.h"
extern "C" int source();
double logarithm(double);
int main() {
    int from = source(), to = 0;
    algo::copy_n(&from, 1, &to);
    return to != 1 || logarithm(to) != 0;
}
