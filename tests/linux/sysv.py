import subprocess

from separate_support import arm64, check, launch, only


@only(arm64)
def test_stack_tail_calls(compiler, work):
    # Require a tail call even when the last two stack arguments change places.
    args = [compiler, "-O3", "-Werror=musttail", "forward.c"]
    subprocess.run([*args, "-o", "whole"], cwd=work, check=True)
    launch(work, "whole", (0, "", ""))
    subprocess.run([*args, "--separate", "-c", "-o", "unit.o"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "unit.o", "-o", "linked"], cwd=work, check=True)
    launch(work, "linked", (0, "", ""))


def test_record_abi(compiler, work):
    # Optimized host code can leave high bits of narrow values unspecified.
    subprocess.run(["cc", "-O2", "-shared", "-fPIC", "host.c", "-o", "librecords.so"], cwd=work, check=True)
    check(compiler, work, ["main.c", "callback.c", "-L.", "-lrecords", "-Wl,-rpath,$ORIGIN"], 2, "")


def test_variadic_abi(compiler, work):
    # The caller doesn't know which definition comes from FTLC. Exercise
    # both banks, stack overflow, side effects and an indirect call.
    (work / "sum.c").write_text("""
#include <stdarg.h>
int sum(int n, ...) {
    va_list ap;
    va_start(ap, n);
    int s = 0;
    for (int i = 0; i < n; ++i) {
        s += va_arg(ap, int);
        s += (int)va_arg(ap, double);
    }
    va_end(ap);
    return s;
}
""")
    subprocess.run(["cc", "-Dsum=host", "-shared", "-fPIC", "sum.c", "-o", "libsum.so"], cwd=work, check=True)
    (work / "main.c").write_text("""
int sum(int n, ...), host(int n, ...);
typedef int (*F)(int, ...);
#define INPUT 9, ++x, 2.0, 3, 4.0, 5, 6.0, 7, 8.0, 9, 10.0, 11, 12.0, 13, 14.0, 15, 16.0, 17, 18.0
__attribute__((noinline)) int invoke(F f) {
    int x = 0;
    return f(INPUT);
}
int main(void) {
    int x = 0;
    if (sum(INPUT) != 171 || x != 1) return 1;
    if (host(INPUT) != 172 || x != 2) return 2;
    if (invoke(sum) != 171) return 3;
    if (invoke(host) != 171) return 4;
    return 0;
}
""")
    check(compiler, work, ["main.c", "sum.c", "-L.", "-lsum", "-Wl,-rpath,$ORIGIN"], 2, "")
