import subprocess

from separate_support import check


def test_vector_lanes(compiler, work):
    check(compiler, work, ["divide.c"], 1, "")
    # Repacking scalar lanes through a vector temporary introduced two
    # stack round trips on every iteration even though the result was right.
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "divide.c"], cwd=work, text=True)
    body = ir.split("func divide(", 1)[1].split("\n}", 1)[0]
    assert "Alloca" not in body, body
