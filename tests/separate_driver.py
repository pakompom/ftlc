import json
import os
import subprocess

from separate_support import check


def test_run_from_path(compiler, work):
    # A Clang-built host has no /proc/self/exe. "run" must still find
    # itself, even when argv[0] contains no directory.
    (work / "hello.c").write_text('#include <stdio.h>\nint main(void) { puts("ok"); }\n')
    env = dict(os.environ, PATH=str(compiler.parent) + os.pathsep + os.environ["PATH"])
    out = subprocess.check_output([compiler.name, "run", "-w", "hello.c"], cwd=work, env=env)
    assert out == b"ok\n"


def test_standalone_language(compiler, work):
    # Both argv lists contain the same flags in the same order. Only
    # their position relative to the source determines the language.
    (work / "dialect.c").write_text(r"""
#include <stdio.h>
int main(void) {
#ifdef __cplusplus
    puts("C++");
#else
    puts("C");
#endif
}
""")
    check(compiler, work, ["-x", "c++", "dialect.c"], 1, "C++\n")
    check(compiler, work, ["dialect.c", "-x", "c++"], 1, "C\n")
    # Bundled libraries don't contribute another object. Repeating
    # this invocation should preserve the linked executable.
    args = ["dialect.c", "-lm", "-lpthread"]
    check(compiler, work, args, 1, "C\n")
    before = (work / "test").stat()
    check(compiler, work, args, 0, "C\n")
    assert (work / "test").stat().st_mtime_ns == before.st_mtime_ns


def test_guarded_includes(compiler, work):
    # The planner sees both branches before the preprocessor chooses one.
    # An edit to a disabled dependency should not invalidate the object.
    (work / "prefix.h").write_text("""
#ifndef __FTLC__
#include "other.h"
#else
#define VALUE 42
#endif
""")
    (work / "main.cpp").write_text('#include "prefix.h"\nint main() { return VALUE != 42; }')
    other = work / "other.h"
    other.write_text("#error inactive\n")
    check(compiler, work, ["main.cpp"], 1, "")
    other.write_text("#include <map>\n#define VALUE std::map<int,int>{{1,42}}[1]\n")
    check(compiler, work, ["main.cpp"], 0, "")
    # Scanning main.cpp can skip the include before it discovers that an
    # earlier header removed the predefined macro. Supply the late STL type.
    (work / "override.h").write_text("#undef __FTLC__\n")
    (work / "prefix.h").write_text('#include "override.h"\n' + (work / "prefix.h").read_text())
    check(compiler, work, ["main.cpp"], 1, "")


def test_scanned_lines(compiler, work):
    # Dense newlines exhaust byte-sized counters. Keep the final include
    # unaligned and beyond the first parallel lexer chunk.
    (work / "value.h").write_text("#define VALUE 5\n")
    source = work / "main.cpp"
    for lines in (262147, 262164):
        source.write_text("\n" * lines + '/* #include "unused.h" */\n#include "value.h"\n'
                          '#include <cstdio>\nint main() { printf("%d %d", __LINE__, VALUE); }')
        check(compiler, work, ["main.cpp"], 1, f"{lines + 4} 5")


def test_language_guards(compiler, work):
    # Each source sees the same header through a different language
    # branch. A change to either leaf must rebuild just its reader.
    (work / "shared.h").write_text("""
#ifdef __cplusplus
#include "cpp.h"
extern "C" int part(void);
#else
#include "c.h"
#endif
""")
    (work / "part.c").write_text('#include "shared.h"\nint part(void) { return VALUE; }')
    (work / "main.cpp").write_text(r"""
#include "shared.h"
#include <cstdio>
int main() { printf("%d %d", part(), VALUE); }
""")
    c, cpp = work / "c.h", work / "cpp.h"
    c.write_text("#define VALUE 11\n")
    cpp.write_text("#define VALUE 22\n")
    inputs = ["part.c", "main.cpp"]
    check(compiler, work, inputs, 2, "11 22")
    c.write_text("#define VALUE 33\n")
    check(compiler, work, inputs, 1, "33 22")
    cpp.write_text("#define VALUE 44\n")
    check(compiler, work, inputs, 1, "33 44")


def test_header_search(compiler, work):
    # A generated header can appear earlier in the search order between
    # builds. Once shadowed, the old header is no longer a dependency.
    for folder in ("generated", "defaults"):
        (work / folder).mkdir()
    fallback = work / "defaults/config.h"
    override = work / "generated/config.h"
    fallback.write_text("#define LIMIT 10\n")
    (work / "limit.c").write_text("#include <config.h>\nint limit(void) { return LIMIT; }")
    (work / "main.c").write_text(r"""
#include <stdio.h>
int limit(void);
int main(void) { printf("%d", limit()); }
""")
    inputs = ["-Igenerated", "-Idefaults", "main.c", "limit.c"]
    check(compiler, work, inputs, 2, "10")
    override.write_text("#define LIMIT 20\n")
    check(compiler, work, inputs, 1, "20")
    fallback.write_text("#define LIMIT 30\n")
    check(compiler, work, inputs, 0, "20")
    override.unlink()
    check(compiler, work, inputs, 1, "30")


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


def test_embedded_files(compiler, work):
    # Neither a missing resource nor a failed probe before the selected
    # directory appears in a make depfile. Both affect a cached build.
    for folder in ("first", "second"):
        (work / folder).mkdir()
    (work / "pixel.h").write_text("""#pragma once
#if __has_embed("pixel.bin")
static unsigned char pixel[] = {
#embed "pixel.bin"
};
#else
static unsigned char pixel[] = {0};
#endif
""")
    (work / "read.cpp").write_text('#include "pixel.h"\nint read_pixel() { return pixel[0]; }')
    (work / "show.cpp").write_text('#include <cstdio>\nint read_pixel(); int main() { printf("%d", read_pixel()); }')
    args = ["--embed-directory", "first", "--embed-dir=second", "read.cpp", "show.cpp"]
    check(compiler, work, args, 2, "0")
    (work / "second/pixel.bin").write_bytes(b"B")
    check(compiler, work, args, 1, "66")
    (work / "first/pixel.bin").write_bytes(b"A")
    check(compiler, work, args, 1, "65")
    check(compiler, work, args, 0, "65")

    # Ordinary -c stores source. Each object must replay the header with
    # its own search paths, just as a native object does at compile time.
    (work / "other.cpp").write_text('#include "pixel.h"\nint other() { return pixel[0]; }')
    (work / "pair.cpp").write_text('int read_pixel(), other(); int main() { return read_pixel()!=65 || other()!=66; }')
    for flags in ([], ["--separate"]):
        for name, folder in (("read", "first"), ("other", "second")):
            subprocess.run([compiler, *flags, "-c", "-MMD", "--embed-directory", folder, name + ".cpp"],
                           cwd=work, check=True)
            assert folder + "/pixel.bin" in (work / (name + ".d")).read_text()
        subprocess.run([compiler, *flags, "other.o", "read.o", "pair.cpp", "-o", "pair"], cwd=work, check=True)
        subprocess.run([work / "pair"], cwd=work, check=True)


def test_assembler_names(compiler, work):
    # The C++ declaration keeps its own pointed-to type for overload
    # resolution. Calls, function addresses and data still use the C labels.
    (work / "client.cpp").write_text("""
namespace api {
struct Client { int n; };
extern "C" Client* read_handle(int) __asm__("fetch");
extern int n __asm__("counter");
}
int read(api::Client* p) { return p->n; }
int read(void*) { return -1; }
int main() {
    auto f = &api::read_handle;
    return read(api::read_handle(api::n)) != 16 || read(f(10)) != 17;
}
""")
    (work / "server.c").write_text("""
struct Server { int n; };
int counter = 9;
static struct Server value;
struct Server* fetch(int v) { value.n = v + 7; return &value; }
""")
    sources = ["client.cpp", "server.c"]
    check(compiler, work, sources, 2, "")
    check(compiler, work, sources[::-1], 0, "")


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
    (work / "client.c").write_text(r"""
#include <stdio.h>
int adjust(int x) { return x + 1; }
int price(int), stable(int);
int main(void) {
    int a = stable(1), b = stable(4);
    printf("%d %d %d\n", a, b, price(5));
}
""")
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
    subprocess.run([compiler, "--separate", "generated.o", "client.c", "-o", "client"],
                   check=True, cwd=work)
    assert subprocess.check_output([work / "client"], text=True) == "12 16 15\n"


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
    (work / "sum.c").write_text(r"""
#include <stdlib.h>
#include <stdio.h>
int *values, n;
int preferred(void);
int main(void) {
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += values[i];
    free(values);
    printf("%d %d %d\n", n, sum, preferred());
}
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


def test_live(compiler, work):
    # Both inlined callers and callees need the new definition. Change
    # different bodies before a refresh, then recover from a failed edit.
    header = work / "value.h"
    header.write_text("#define VALUE 4\n")
    source = work / "counter.cpp"
    code = """#include <stdio.h>
#include "value.h"
#ifdef VALUE
struct Counter { int n; int read(); };
__attribute__((export_name("leaf_abi"))) int leaf(int x) { return x + VALUE; }
int Counter::read() { return leaf(n) * 2; }
#endif
int main() { printf("%d\\n", Counter{3}.read()); }
"""
    source.write_text(code)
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
