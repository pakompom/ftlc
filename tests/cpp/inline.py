import subprocess

from separate_support import Program, check


test_shared_init = Program("other.cpp", "main.cpp")
test_inline_declarations = Program("-O0", "other.cpp", "main.cpp")


def test_loop_leaf(compiler, work):
    check(compiler, work, ["scan.cpp"], 1, "")
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "scan.cpp"], cwd=work, text=True)
    scan = ir.split("func scan(", 1)[1].split("\n}", 1)[0]
    assert "Call @Cursor::advance" not in scan, scan


def test_friend_visibility(compiler, work):
    sources = ["other.cpp", "main.cpp"]
    check(compiler, work, sources, 2, "")
    # A forward declaration does not bring the inline friend into scope.
    result = subprocess.run([compiler, "--cache=off", "-DFORWARD", *sources, "-o", "invalid"],
                            cwd=work, text=True, capture_output=True)
    assert result.returncode and "multiple definition of 'scale" in result.stderr, result.stderr
