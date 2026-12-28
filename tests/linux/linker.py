import subprocess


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
