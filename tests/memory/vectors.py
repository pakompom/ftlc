import subprocess

from separate_support import arm64, check


def test_vector_lanes(compiler, work):
    check(compiler, work, ["divide.c"], 1, "")
    # Repacking scalar lanes through a vector temporary introduced two
    # stack round trips on every iteration even though the result was right.
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "divide.c"], cwd=work, text=True)
    body = ir.split("func divide(", 1)[1].split("\n}", 1)[0]
    assert "Alloca" not in body, body


def test_gnu_vectors(compiler, work):
    (work / "pixels.cpp").write_text((work / "pixels.c").read_text())
    for name in ("pixels.c", "pixels.cpp"):
        check(compiler, work, [name], 1, "")
        ir = subprocess.check_output([compiler, "-O3", "--emit-ir", name], cwd=work, text=True)
        # Integer lane inserts and indexed multiplies are NEON rewrites.
        for fn in (("project", "patch", "scale_lane") if arm64 else ("project",)):
            body = ir.split(f"func {fn}(", 1)[1].split("\n}", 1)[0]
            assert "Alloca" not in body, body
        if not arm64:
            continue
        # A reversal of either input needs no permutation tables on arm64.
        body = ir.split("func reverse_second(", 1)[1].split("\n}", 1)[0]
        assert "VConst" not in body, body
