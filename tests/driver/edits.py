import json
import subprocess

from separate_support import check, macos, only


def test_failed_edit(compiler, work):
    # A rejected edit must not mark the old object as current or discard
    # the caller. Fix the callee in place and repeat the same command.
    files = ["main.c", "value.c"]
    (work / "main.c").write_text(r"""
#include <stdio.h>
int value(void);
int main(void) { printf("%d", value()); }
""")
    source = work / "value.c"
    source.write_text("int value(void) { return 12; }")
    check(compiler, work, files, 2, "12")
    source.write_text("int value(void) { return missing; }")
    failed = subprocess.run([compiler, "--separate", "-j4", "-O3", "-w", *files, "-o", "test"],
                            cwd=work, text=True, capture_output=True)
    assert failed.returncode == 1 and "missing" in failed.stderr, failed
    source.write_text("int value(void) { return 34; }")
    check(compiler, work, files, 1, "34")
    check(compiler, work, files, 0, "34")


def test_musttail(compiler, work):
    # A cached body cannot replay a codegen warning. Recompile the marked
    # calls after an unrelated edit, even in a unit with a function pack.
    (work / "callee.c").write_text("""
long inc(long x) { return x + 1; }
long last(long a,long b,long c,long d,long e,long f,long g,long h,long i) { return i; }
""")
    caller = "/*" + " " * (4 << 20) + """*/
long inc(long), last(long,long,long,long,long,long,long,long,long);
__attribute__((noinline)) long fast(long x) { [[clang::musttail]] return inc(x); }
__attribute__((noinline)) long slow(long x) {
    __attribute__((musttail)) return last(1,2,3,4,5,6,7,8,x);
}
"""
    for compiled, value in [(2, 41), (1, 42)]:
        (work / "caller.c").write_text(caller + f"int main(void) {{ return fast(slow({value})) != {value+1}; }}")
        cmd = [compiler, "--separate", "-O3", "--time=json", "caller.c", "callee.c", "-o", "test"]
        err = subprocess.run(cmd, check=True, cwd=work, text=True, capture_output=True).stderr
        assert err.count("[-Wmusttail]") == 1 and "passed on the stack" in err, err
        assert json.loads(err.splitlines()[-1])["compiled"] == compiled, err
        subprocess.run([work / "test"], check=True, cwd=work)


def test_large_source(compiler, work):
    # Reach the large-file policy without generating thousands of test
    # functions. Reorder definitions so surviving code has to bind its
    # global, TLS and call references in the new module.
    padding = "/*" + " " * (4 << 20) + "*/\n"
    unit = work / "generated.c"
    steady = """
extern int adjust(int);
_Thread_local int serial = 10;
int stable(int n) { return adjust(n) + serial++; }
"""
    folded = """
static const int rate = 3;
static const int *const ptr = &rate;
int price(int n) { return n * *ptr; }
"""
    files = ["generated.c", "client.c"]
    unit.write_text(padding + steady + folded)
    check(compiler, work, files, 2, "12 16 15\n")
    unit.write_text(padding + folded.replace("= 3", "= 7") + steady)
    stats = check(compiler, work, files, 1, "12 16 35\n")
    assert stats["functions_reused"] and stats["functions_generated"], stats

    # Build systems compile the same unit directly. A timed edit still
    # reuses functions, while --cache can replay both build outputs.
    def obj(*flags):
        cmd = [compiler, "--separate", "-O3", "-c", "-MMD", "-MF", "generated.d",
               "generated.c", "-o", "generated.o", *flags]
        return subprocess.run(cmd, check=True, cwd=work, capture_output=True, text=True).stderr
    obj("--cache")
    unit.write_text(padding + steady + folded)
    stats = json.loads(obj("--time=json"))
    assert stats["functions_reused"] and stats["functions_generated"], stats
    assert "functions_reused" not in json.loads(obj("--cache=off", "--time=json"))
    obj("--cache")
    (work / "generated.o").unlink()
    (work / "generated.d").unlink()
    obj("--cache")
    assert "generated.c" in (work / "generated.d").read_text()
    # A directly linked object affects only the link. Replacing it
    # must change the result without recompiling the client.
    inputs = ["generated.o", "client.c"]
    check(compiler, work, inputs, 0, "12 16 15\n")
    before = (work / "test").stat().st_mtime_ns
    check(compiler, work, inputs, 0, "12 16 15\n")
    assert (work / "test").stat().st_mtime_ns == before
    unit.write_text(padding + folded.replace("= 3", "= 7") + steady)
    obj("--cache")
    check(compiler, work, inputs, 0, "12 16 35\n")


@only(macos)
def test_live(compiler, work):
    # Both inlined callers and callees need the new definition. Change
    # different bodies before a refresh, then recover from a failed edit.
    header = work / "value.h"
    header.write_text("#define VALUE 4\n")
    source = work / "counter.cpp"
    code = source.read_text()
    cmd = [compiler, "-O3", "-w", "--live=counter.cpp", "counter.cpp", "-o", "test"]
    with subprocess.Popen(cmd, cwd=work, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, text=True) as proc:
        def edit(text, expected):
            if text:
                source.write_text(text)
                proc.stdin.write("\n")
                proc.stdin.flush()
            status = proc.stdout.readline()
            if expected is None:
                assert status == "ftlc: 1\n", status
            else:
                assert status == "ftlc: 0\n", status
                assert int(subprocess.check_output([work / "test"])) == expected
        edit(None, 14)
        code = code.replace("x + VALUE", "2 * x + VALUE")
        edit(code, 20)
        code = code.replace("leaf(n) * 2", "leaf(n) * 3")
        edit(code, 30)
        edit(code.replace("leaf(n)", "unknown(n)"), None)
        edit(code, 30)
        header.write_text("#define VALUE 6\n")
        edit(code, 36)
        edit(code.replace("Counter{3}", "Counter{5}"), 48)
        proc.stdin.close()
        assert proc.wait(timeout=5) == 0
        errors = proc.stderr.read()
        assert "3 editable bodies" in errors, errors
        assert "unknown(n)" in errors and "internal compiler error" not in errors, errors
