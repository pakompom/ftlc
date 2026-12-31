import os
import subprocess

from separate_support import check, macos


def test_builtin_probes(compiler, work):
    for language in ("c", "c++"):
        check(compiler, work, ["-x", language, "main.c"], 1, "")


def test_exception_mode(compiler, work):
    sources = ["main.cpp", "call.cpp"]
    check(compiler, work, ["-fno-exceptions", *sources], 2, "off\n")
    check(compiler, work, ["-fno-exceptions", *sources], 0, "off\n")
    check(compiler, work, ["-fno-exceptions", "-fexceptions", *sources], 2, "on\n")
    for statement in ("throw 1;", "try {} catch (...) {}"):
        (work / "bad.cpp").write_text("int main() { " + statement + " }")
        result = subprocess.run([compiler, "-fno-exceptions", "-fsyntax-only", "bad.cpp"],
                                cwd=work, text=True, capture_output=True)
        assert result.returncode and "-fno-exceptions" in result.stderr, result


def test_run_from_path(compiler, work):
    # A Clang-built host has no /proc/self/exe. "run" must still find
    # itself, even when argv[0] contains no directory.
    (work / "hello.c").write_text('#include <stdio.h>\nint main(void) { puts("ok"); }\n')
    env = dict(os.environ, PATH=str(compiler.parent) + os.pathsep + os.environ["PATH"])
    out = subprocess.check_output([compiler.name, "run", "-w", "hello.c"], cwd=work, env=env)
    assert out == b"ok\n"


def test_cached_run(compiler, work):
    source = work / "main.c"
    source.write_text("int main(void) { return 17; }\n")
    cmd = [compiler, "run", source.name]
    assert subprocess.run(cmd, cwd=work).returncode == 17
    # Replacing an unchanged program makes macOS check it again on launch.
    program, = (p for p in (work / "cache/run").iterdir() if not p.suffix)
    before = program.stat()
    assert subprocess.run(cmd, cwd=work).returncode == 17
    assert os.path.samestat(before, program.stat())
    verified = subprocess.run(cmd, cwd=work, env=dict(os.environ, FTLC_CACHE_VERIFY="full"),
                              capture_output=True, text=True)
    assert verified.returncode == 17 and "complete result verified" in verified.stderr, verified
    source.write_text("int main(void) { return 23; }\n")
    assert subprocess.run(cmd, cwd=work).returncode == 23


def test_standalone_language(compiler, work):
    # Both argv lists contain the same flags in the same order. Only
    # their position relative to the source determines the language.
    check(compiler, work, ["-x", "c++", "dialect.c"], 1, "C++\n")
    check(compiler, work, ["dialect.c", "-x", "c++"], 1, "C\n")
    # Bundled libraries don't contribute another object. Repeating
    # this invocation should preserve the linked executable.
    args = ["dialect.c", "-lm", "-lpthread"]
    check(compiler, work, args, 1, "C\n")
    before = (work / "test").stat()
    check(compiler, work, args, 0, "C\n")
    assert (work / "test").stat().st_mtime_ns == before.st_mtime_ns


def test_assembler_names(compiler, work):
    # The C++ declaration keeps its own pointed-to type for overload
    # resolution. Calls, function addresses and data still use the C labels.
    sources = ["client.cpp", "server.c"]
    check(compiler, work, sources, 2, "")
    check(compiler, work, sources[::-1], 0, "")


def test_shared_runtime(compiler, work):
    # Each initializer grows the same allocation. Only one unit changes on
    # the second build, and every initializer must still run exactly once.
    files = [f"init{i}.c" for i in range(8)]
    for i, path in enumerate(files):
        (work / path).write_text(f"""
#include <stdlib.h>
extern int *values, n;
__attribute__((weak)) int preferred(void) {{ return {i}; }}
__attribute__((constructor)) static void init(void) {{
    values = realloc(values, (n + 1) * sizeof(int));
    values[n++] = {i};
}}
""")
    files.append("sum.c")
    check(compiler, work, files, 9, "8 28 0\n")
    # The first weak definition is compiled last on a warm edit.
    one = work / files[0]
    one.write_text(one.read_text().replace("= 0;", "= 10;"))
    check(compiler, work, files, 1, "8 38 0\n")
    # A changed link set must run even when all remaining objects are current.
    check(compiler, work, files[1:], 0, "7 28 1\n")
    two = work / files[2]
    two.write_text(two.read_text().replace("__attribute__((weak)) ", ""))
    check(compiler, work, files[1:], 1, "7 28 2\n")


def test_archives(compiler, work):
    # The first member is required only by the second. The third member's
    # constructor must stay out of the executable.
    (work / "root.c").write_text("int value(void); int main(void) { return value() != 42; }")
    (work / "leaf.c").write_text("int base = 41;")
    (work / "middle.c").write_text("extern int base; int value(void) { return base + 1; }")
    (work / "unused.c").write_text("extern int base; __attribute__((constructor)) void init(void) { base = 0; }")
    subprocess.run([compiler, "--separate", "-c", "root.c", "leaf.c", "middle.c", "unused.c"], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libtest.a", "leaf.o", "middle.o", "unused.o"], cwd=work, check=True)
    check(compiler, work, ["root.o", "-L.", "-ltest"], 0, "")


def test_source_archive(compiler, work):
    # The source scan sees neither main nor the names used by the header.
    # Recover all three from ordinary -c members even on a hosted link.
    (work / "root.c").write_text("int calc(void); int main(void) { return calc() != 42; }")
    (work / "leaf.c").write_text("int base = 41;")
    (work / "middle.c").write_text("int value(void) { return 1; }")
    (work / "total.h").write_text("extern int base; int value(void); static inline int sum(void) { return value() + base; }")
    (work / "calc.c").write_text('#include "total.h"\nint calc(void) { return sum(); }')
    subprocess.run([compiler, "-c", "root.c", "leaf.c", "middle.c"], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "liball.a", "root.o", "leaf.o", "middle.o"], cwd=work, check=True)
    subprocess.run([compiler, "calc.c", "liball.a", "-lz" if macos else "-ldl", "-o", "app"], cwd=work, check=True)
    subprocess.run([work / "app"], cwd=work, check=True)


def test_stdbool_scope(compiler, work):
    (work / "with.c").write_text("""
#include <stdbool.h>
#if !true || false || !__bool_true_false_are_defined
#error expected the stdbool macros
#endif
int read_flag(void) { bool flag = true; return flag; }
""")
    (work / "without.c").write_text("""
#if true || defined(__bool_true_false_are_defined)
#error stdbool.h leaked across files
#endif
typedef int bool;
enum { false = 10, true = 41 };
int read_flag(void);
int main(void) {
    bool result = true + read_flag();
    return result != 42 || false != 10;
}
""")
    check(compiler, work, ["-std=gnu11", "with.c", "without.c"], 2, "")
