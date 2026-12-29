import subprocess

from separate_support import Program, check


test_shared_init = Program("other.cpp", "main.cpp")
test_inline_declarations = Program("-O0", "other.cpp", "main.cpp")


def test_loop_leaf(compiler, work):
    check(compiler, work, ["scan.cpp"], 1, "")
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "scan.cpp"], cwd=work, text=True)
    scan = ir.split("func scan(", 1)[1].split("\n}", 1)[0]
    assert "Call @Cursor::advance" not in scan, scan
    assert "Call @at " not in scan and "Call @fail" in scan, scan


def test_loop_exception(compiler, work):
    check(compiler, work, ["scan.cpp"], 1, "")
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "scan.cpp"], cwd=work, text=True)
    scan = ir.split("func scan(", 1)[1].split("\n}", 1)[0]
    # The exception flag is the only global in scan. A successful inlined
    # bounds check must not reload it at the join with the throwing path.
    flags = {line.split(":")[0].strip() for line in scan.splitlines() if " = GlobalAddr " in line}
    checks = [line for line in scan.splitlines() if " = Load." in line and line.split()[-1] in flags]
    assert len(checks) <= scan.count("Call @check "), scan
    # fail() never rejoins the loop. Both span fields should be invariant.
    count = ir.split("func count(", 1)[1].split("\n}", 1)[0]
    assert count.split(" = Phi ", 1)[0].count(" = Load.") >= 2, count


def test_friend_visibility(compiler, work):
    sources = ["other.cpp", "main.cpp"]
    check(compiler, work, sources, 2, "")
    # A forward declaration does not bring the inline friend into scope.
    result = subprocess.run([compiler, "--cache=off", "-DFORWARD", *sources, "-o", "invalid"],
                            cwd=work, text=True, capture_output=True)
    assert result.returncode and "multiple definition of 'scale" in result.stderr, result.stderr


def test_library_cleanup(compiler, work):
    # Linking a library must not make free look as if it could throw. The
    # cleanup paths then have no pending exception to put aside.
    check(compiler, work, ["main.cpp", "-lz"], 1, "3\ncaught 1\n9\n12\ncaught 6\ncaught 6\n")
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "main.cpp", "-lz"], cwd=work, text=True)
    chain = ir.split("func chain(", 1)[1].split("\n}", 1)[0]
    assert chain.count(" = GlobalAddr ") == 1, chain


def test_cleanup_order(compiler, work):
    check(compiler, work, ["main.cpp"], 1, (work / "expected.txt").read_text())
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "main.cpp"], cwd=work, text=True)
    # Exceptional paths share the releases they have in common. With a copy
    # for each call that can throw, this function had almost 300 calls.
    nested = ir.split("func nested(", 1)[1].split("\n}", 1)[0]
    assert nested.count("Call @") < 200, nested
