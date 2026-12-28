import json
from pathlib import Path
import subprocess

from separate_support import long_case


def test_branch_islands(compiler, work):
    src = Path(__file__).resolve().parents[2] / "src"
    subprocess.run([compiler, "-std=c++23", "-DFTL_ARCH_A64", "-DFTL_OS_MACOS", "-I", src,
                    "-O3", "branches.cpp", "-o", "branches"], cwd=work, check=True)
    subprocess.run(["./branches"], cwd=work, check=True)


def test_assembly(compiler, work):
    listing = subprocess.check_output([compiler, "-S", "-O3", "kernel.c", "-o", "-"],
                                      cwd=work, text=True)
    assert "_send:" in listing and "_consume$stub" in listing, listing
    mix = listing.split("_mix:", 1)[1].split("\n\n", 1)[0]
    assert "fmla" in mix and "dup" not in mix and "sp" not in mix, mix
    subprocess.run([compiler, "-S", "-Odev", "kernel.c"], cwd=work, check=True)
    assert "-Odev" in (work / "kernel.s").read_text()


@long_case
def test_debug_lines(compiler, work):
    helper = work / "helper.c"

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
