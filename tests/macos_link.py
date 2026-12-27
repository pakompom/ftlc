import json
import subprocess


def test_debug_lines(compiler, work):
    (work / "main.c").write_text("int add(int, int);\nint main(void) {\n    return add(4, 5) != 9;\n}\n")
    helper = work / "helper.c"
    helper.write_text("int add(int a, int b) {\n    int sum = a + b;\n    return sum;\n}\n")

    def check(line, *args, compiled=None):
        build = subprocess.run([compiler, *args, "--time=json", "-o", "app"], cwd=work,
                               stderr=subprocess.PIPE, check=True)
        if compiled is not None:
            assert json.loads(build.stderr)["compiled"] == compiled, build.stderr
        subprocess.run(["./app"], cwd=work, check=True)
        # LLDB otherwise silently leaves unresolved breakpoints pending.
        out = subprocess.check_output(["lldb", "-x", "-b", "-o", f"b helper.c:{line}",
                                       "-o", "b main.c:3", "app"], cwd=work, text=True)
        assert f"at helper.c:{line}," in out and "at main.c:3," in out, out

    check(2, "-g", "main.c", "helper.c")
    check(2, "-g", "--separate", "main.c", "helper.c", compiled=2)
    # Only the edited unit moves its lines. The caller is reused from disk.
    helper.write_text("\n" + helper.read_text())
    check(3, "-g", "--separate", "main.c", "helper.c", compiled=1)
    # Linking objects without repeating -g must still preserve both files.
    for source in ("main.c", "helper.c"):
        subprocess.run([compiler, "-g", "--separate", "-c", source], cwd=work, check=True)
    check(3, "--separate", "helper.o", "main.o")


def test_link(compiler, work):
    def run(*cmd):
        subprocess.run(cmd, cwd=work, check=True)

    # The unversioned search name is deliberately different from the
    # install name. Both data and code addresses must agree with Clang,
    # including pointers initialized in the file before main runs.
    (work / "probe.c").write_text("""
int slots[] = {10, 20, 30};
int read_slot(int i) { return slots[i]; }
int (*address(void))(int) { return read_slot; }
int *last(void) { return slots+2; }
""")
    (work / "client.c").write_text("""
extern int slots[], read_slot(int), (*address(void))(int), *last(void);
static int (*volatile f)(int) = read_slot;
static int *volatile p = slots+2;
int main(void) {
    if (f != address() || &read_slot != f || last() != p || *p != 30) return 1;
    slots[1] += 22;
    return f(1) != 42 || read_slot(1) != 42;
}
""")

    def install(version):
        name = f"libprobe.{version}.dylib"
        run("clang", "-dynamiclib", "probe.c", "-Wl,-install_name,@rpath/" + name, "-o", name)
        (work / "next.dylib").symlink_to(name)
        (work / "next.dylib").replace(work / "libprobe.dylib")

    install(2)
    conflict = subprocess.run([compiler, "client.c", "-L.", "-lprobe", "-o", "libprobe.2.dylib"],
                              cwd=work, stderr=subprocess.PIPE)
    assert conflict.returncode and b"same as output" in conflict.stderr, conflict.stderr
    run(compiler, "--separate", "-O3", "-c", "client.c")
    for args in (["client.c", "-O0", "-L.", "-lprobe"], ["--separate", "client.o", "libprobe.dylib"]):
        run(compiler, *args, "-Wl,-rpath,@loader_path", "-o", "client")
        run("./client")

    # A library upgrade changes the executable's LC_LOAD_DYLIB but
    # leaves the compiled caller usable. Keep the old image on disk so
    # skipping the required relink would actually run the old function.
    (work / "edit.c").write_text("int read_slot(int); int main(void) { return read_slot(0); }")

    def build(compiled, result):
        link = subprocess.run([compiler, "--separate", "edit.c", "-L.", "-lprobe",
                               "-Wl,-rpath,@loader_path", "-o", "edit", "--time=json"],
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

    # The SDK's OpenGL stub re-exports libGL. Taking the address exercises
    # that path without requiring an active graphics context or a window.
    root = work / "Frameworks" / "Point.framework"
    (root / "Headers").mkdir(parents=True)
    (root / "Headers" / "Point.h").write_text('extern "C" int point(int);\n')
    (work / "point.c").write_text("int point(int value) { return value*6; }\n")
    run("clang", "-dynamiclib", "point.c", "-Wl,-install_name,@rpath/Point.framework/Point",
        "-o", root / "Point")
    (work / "app.cpp").write_text("""
#include <Point/Point.h>
#include <OpenGL/gl3.h>
#include <zlib.h>
static auto volatile query = &glGetString;
int main() {
    return !query || point(7) != 42 || crc32(0, (const Bytef*)"123456789", 9) != 0xcbf43926UL;
}
""")
    for mode in (["-FFrameworks", "-framework", "Point"],
                 ["--separate", "-iframework", "Frameworks", root / "Point"]):
        run(compiler, *mode, "-w", "app.cpp",
            "-Wl,-framework,OpenGL", "-lz", "-Wl,-rpath,@loader_path/Frameworks", "-o", "app")
        run("./app")
