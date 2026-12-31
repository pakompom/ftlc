import json
import subprocess

from separate_support import launch, long_case


def test_cached_library(compiler, work):
    # The linker copies the install name into the executable. Rewriting
    # the link input in place keeps its inode but changes this name.
    (work / "main.c").write_text("int answer(void); int main(void) { return answer(); }\n")
    for value in (1, 2):
        lib = f"lib{value}.dylib"
        (work / "answer.c").write_text(f"int answer(void) {{ return {value}; }}\n")
        subprocess.run(["clang", "-dynamiclib", "answer.c", "-install_name", "@loader_path/" + lib,
                        "-o", lib], cwd=work, check=True)
        (work / "libchoice.dylib").write_bytes((work / lib).read_bytes())
        for _ in range(2):
            subprocess.run([compiler, "--cache", "main.c", "libchoice.dylib", "-o", "app"], cwd=work, check=True)
            launch(work, "app", (value, "", ""))


@long_case
def test_output(compiler, work):
    def run(*cmd):
        p = subprocess.run(cmd, cwd=work, stderr=subprocess.PIPE)
        assert p.returncode == 0, (cmd, p.returncode, p.stderr)
        return p.stderr

    lib = "liboutput.dylib"
    output = ["-install_name", "@rpath/" + lib, "-o", lib]
    inputs = ["-O3", "plugin.cpp", "rows.c", *output]
    run(compiler, "-dynamiclib", *inputs)
    run("codesign", "--verify", lib)
    run("clang", "host.c", "-o", "loader")
    run("./loader", "6", "public")
    # Plain -c objects are parsed together. A different unit's declarations
    # must not override the defining unit's visibility in either link order.
    run(compiler, "-c", "-fvisibility=hidden", "rows.c")
    run(compiler, "-c", "declarations.c")
    for pair in [("rows.o", "declarations.o"), ("declarations.o", "rows.o")]:
        run(compiler, "-dynamiclib", "plugin.cpp", *pair, *output)
        run("./loader", "6")
    for cc, host in [("clang", "client"), (compiler, "native")]:
        run(cc, "-DLINK", "host.c", "-L.", "-loutput", "-Wl,-rpath,@loader_path", "-o", host)

    def build(count):
        stats = run(compiler, "--separate", "-shared", "-fvisibility=hidden", "--time=json", *inputs)
        assert json.loads(stats)["compiled"] == count, stats

    build(2)
    run("./native", "6")
    src = work / "rows.c"
    src.write_text(src.read_text().replace("return 6", "return 8"))
    build(1)
    # All three hosts must see the edited library without relinking.
    for host in ["./loader", "./client", "./native"]:
        run(host, "8")
