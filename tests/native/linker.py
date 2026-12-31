import json
import subprocess
import sys

from separate_support import Program, check


test_environment = Program("main.cpp")


def test_section_symbols(compiler, work):
    sources = ["main.c", "data.c"]
    check(compiler, work, sources, 2, "49")
    data = work / "data.c"
    data.write_text(data.read_text().replace("b = 7", "b = 9"))
    check(compiler, work, sources, 1, "51")


def test_link(compiler, work):
    def run(*cmd):
        subprocess.run(cmd, cwd=work, check=True)

    mac = sys.platform == "darwin"
    library = "libprobe.dylib" if mac else "libprobe.so"
    rpath = "-Wl,-rpath," + ("@loader_path" if mac else "$ORIGIN")

    # The unversioned search name is deliberately different from the
    # install name. Both data and code addresses must agree with the library,
    # including pointers initialized in the file before main runs.
    def install(version):
        name = f"libprobe.{version}.dylib" if mac else f"libprobe.so.{version}"
        if mac:
            run("clang", "-dynamiclib", "probe.c", "-Wl,-install_name,@rpath/" + name, "-o", name)
        else:
            run("cc", "-shared", "-fPIC", "probe.c", "-Wl,-soname," + name, "-o", name)
        (work / "next").symlink_to(name)
        (work / "next").replace(work / library)
        return name

    original = install(2)
    conflict = subprocess.run([compiler, "client.c", "-L.", "-lprobe", "-o", original],
                              cwd=work, stderr=subprocess.PIPE)
    assert conflict.returncode and b"same as output" in conflict.stderr, conflict.stderr
    run(compiler, "--separate", "-O3", "-c", "client.c")
    cases = [["client.c", "-O0", "-L.", "-lprobe"], ["--separate", "client.o", library]]
    if not mac:
        cases.append(["--separate", "-pie", "-g", "-O3", "client.c", "-L.", "-lprobe"])
    for args in cases:
        run(compiler, *args, rpath, "-o", "client")
        run("./client")

    if not mac:
        # Without a SONAME, -l must record a search name rather than the
        # build directory. Check both this and the older SysV hash format
        # by running from another directory with no library of its own.
        run("cc", "-shared", "-fPIC", "probe.c", "-Wl,--hash-style=sysv", "-o", "libplain.so")
        run(compiler, "--separate", "client.o", "-L.", "-lplain", rpath, "-o", "client")
        (work / "elsewhere").mkdir()
        subprocess.run(["../client"], cwd=work / "elsewhere", check=True)

    # A library upgrade changes the executable's dependency but
    # leaves the compiled caller usable. Keep the old image on disk so
    # skipping the required relink would actually run the old function.
    def build(compiled, result):
        link = subprocess.run([compiler, "--separate", "edit.c", "-L.", "-lprobe",
                               rpath, "-o", "edit", "--time=json"],
                              cwd=work, stderr=subprocess.PIPE, check=True)
        stats = json.loads(link.stderr)
        assert stats["compiled"] == compiled, stats
        assert subprocess.run(["./edit"], cwd=work).returncode == result
        return (work / "edit").stat().st_mtime_ns

    first = build(1, 10)
    second = build(0, 10)
    assert second == first
    (work / "probe.c").write_text("int read_slot(int i) { return i+11; }")
    install(3)
    build(0, 11)


def test_embedded_data_labels(compiler, work):
    (work / "bytes.c").write_text(r"""
#include <stdint.h>
#include <stdio.h>
#ifdef __APPLE__
#define SECTION ".section __TEXT,__const\n"
#define LABEL(x) ".private_extern _" #x "\n_" #x ":\n"
#else
#define SECTION ".section .rodata\n"
#define LABEL(x) ".globl " #x "\n.hidden " #x "\n" #x ":\n"
#endif
__asm__(SECTION ".balign 16\n"
        LABEL(begin_data) ".incbin \"data.bin\"\n"
        LABEL(end_data) ".byte 0\n.balign 16\n.text\n");
extern const unsigned char begin_data[], end_data[];
static const struct { const unsigned char *first, *last; } block = {begin_data, end_data};
void show(void) {
    printf("%d %d %d %d\n", (int)((uintptr_t)begin_data % 16), (int)(end_data - begin_data),
           (int)(block.last - block.first), block.last[-1]);
}
""")
    (work / "main.c").write_text(r"""
#include <stdint.h>
#include <stdio.h>
extern const unsigned char begin_data[], end_data[];
static const unsigned char *volatile last = end_data - 1;
void show(void);
int main(void) {
    show();
    printf("%d %d\n", (int)((uintptr_t)end_data - (uintptr_t)begin_data), *last);
}
""")
    for data, compiled in ((b"abc", 2), (b"abcde", 1)):
        (work / "data.bin").write_bytes(data)
        check(compiler, work, ["main.c", "bytes.c"], compiled,
              f"0 {len(data)} {len(data)} {data[-1]}\n{len(data)} {data[-1]}\n")
