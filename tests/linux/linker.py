import os
import subprocess
import sys

from separate_support import check


def test_jit(compiler, work):
    # The JIT compiles at -O3 and must use the host's map layout.
    for mode in ([], ["--separate"]):
        subprocess.run([compiler, *mode, "-O0", "-std=c++23", "lookup.cpp", "-o", "host"],
                       cwd=work, check=True)
        subprocess.run(["./host", compiler], cwd=work, check=True)


def test_dlopen(compiler, work):
    flags = ["-fdlopen", "-pie", "main.c", "compare.c"]
    check(compiler, work, flags, 2, "3 5 7\n")
    assert (work / "test").read_bytes()[16:18] == b"\x03\0"  # ET_DYN
    source = work / "compare.c"
    source.write_text(source.read_text().replace("x - y", "y - x"))
    check(compiler, work, flags, 1, "7 5 3\n")

    # An object can request the loader even when the link line omits it.
    # The final link can also override the request without recompiling.
    for mode in ([], ["--separate"]):
        def build(*args):
            subprocess.run([compiler, *mode, *args], cwd=work, check=True)
        build("-c", "-fdlopen", "main.c")
        for extra, output in [([], "7 5 3\n"), (["-fno-dlopen"], "static\n"), (["-static"], "static\n")]:
            build(*extra, "main.o", "compare.c", "-o", "app")
            assert subprocess.check_output(["./app"], cwd=work, text=True) == output


def test_interpreter(compiler, work):
    # Use the host's actual glibc loader under a nonstandard path.
    def interpreter(exe):
        headers = subprocess.check_output(["readelf", "-lW", exe], cwd=work, text=True,
                                          env={**os.environ, "LC_ALL": "C"})
        return headers.split("Requesting program interpreter: ")[1].split("]")[0]

    loader = work / "ld-test.so.1"
    loader.symlink_to(interpreter(sys.executable))
    (work / "client.c").write_text("int main(void) { return 0; }")
    check(compiler, work, ["client.c", "-ldl", f"-Wl,--dynamic-linker,{loader}"], 1, "")
    for exe in ("whole", "linked", "test"):
        assert interpreter(exe) == str(loader)


def test_strip(compiler, work):
    # Binutils rebuilds the interpreter and TLS segments from sections.
    (work / "client.c").write_text("""
_Thread_local volatile int state = 17;
int main(void) { return state != 17; }
""")
    subprocess.run([compiler, "--separate", "-g", "-pie", "client.c", "-ldl", "-o", "client"],
                   cwd=work, check=True)
    subprocess.run(["strip", "-o", "stripped", "client"], cwd=work, check=True)
    subprocess.run(["./stripped"], cwd=work, check=True)


def test_versioned_imports(compiler, work):
    # An unversioned ELF reference can resolve to the compatibility ABI
    # even when the static link selected the default (@@) definition.
    (work / "versions.map").write_text("V1 {}; V2 {} V1; V3 {} V2;")
    (work / "library.c").write_text("""
int old_read(void) { return 1; }
int new_read(void) { return 2; }
int old_value = 10, new_value = 30;
__asm__(".symver old_read,query@V1");
__asm__(".symver new_read,query@@V2");
__asm__(".symver old_value,value@V1");
__asm__(".symver new_value,value@@V3");
""")
    (work / "main.c").write_text("""
extern int query(void), value;
int main(void) { return query() != 2 || value != 30; }
""")
    subprocess.run(["cc", "-shared", "-fPIC", "library.c", "-Wl,--version-script,versions.map",
                    "-o", "libversions.so"], cwd=work, check=True)
    for flags in ([], ["--separate", "-pie", "-g"]):
        subprocess.run([compiler, *flags, "main.c", "-L.", "-lversions", "-Wl,-rpath,$ORIGIN", "-o", "app"],
                       cwd=work, check=True)
        subprocess.run(["./app"], cwd=work, check=True)


def test_static_pie(compiler, work):
    # Only the linker knows that the initializer and both pointers survive.
    # Exercise its startup relocator with no system library or loader.
    (work / "state.c").write_text("""
int value = 10;
int *p = &value;
static int get(void) { return *p; }
int (*query)(void) = get;
__attribute__((constructor)) static void init(void) { *p += 2; }
""")
    (work / "main.c").write_text("""
extern int (*query)(void);
int main(void) { return query() != 12; }
""")

    def build(*args):
        subprocess.run([compiler, "--separate", *args], cwd=work, check=True)

    build("-c", "-fPIE", "main.c")
    build("-c", "-fPIC", "state.c")
    build("-static-pie", "main.o", "state.o", "-o", "app")
    assert (work / "app").read_bytes()[16:18] == b"\x03\0"  # ET_DYN
    subprocess.run(["./app"], cwd=work, check=True)
