#include <getopt.h>
#include <string.h>
int main(int argc, char **argv) {
    if (optind || getopt_long(argc, argv, "", nullptr, nullptr) != 42) return 1;
    return strnlen("abc", 42) != 23 || optind != 7;
}
