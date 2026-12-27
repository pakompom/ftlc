import subprocess

from separate_support import check


def test_ext_vector(compiler, work):
    check(compiler, work, ["main.cpp", "shuffle.c"], 2, "")
    for flag, diagnostic in (("INVALID_WRITE", "duplicate vector component"),
                             ("INVALID_LANE", "invalid vector component")):
        result = subprocess.run([compiler, "-fsyntax-only", "-D" + flag, "shuffle.c"],
                                cwd=work, text=True, capture_output=True)
        assert result.returncode and diagnostic in result.stderr, result.stderr
