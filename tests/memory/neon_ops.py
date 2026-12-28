import subprocess

from separate_support import Program, arm64, check, disassembly

enabled = arm64

test_neon_pressure = Program("pressure.c")
test_neon_groups = Program("groups.c")


def test_neon_mixed(compiler, work):
    check(compiler, work, ["-g", "mixed.c"], 1, "")
    # Only the straight-line stores use XOR and only the loop uses addition.
    code = disassembly(work, "test", "mix")
    assert ("eor.16b" in code or ("eor" in code and ".16b" in code)), code
    assert ("add.4s" in code or ("add" in code and ".4s" in code)), code


def test_neon_halves(compiler, work):
    check(compiler, work, ["halves.c"], 1, "")
    # -Odev can leave the vector helpers out of line.
    subprocess.run([compiler, "-Odev", "halves.c", "-o", "dev"], cwd=work, check=True)
    subprocess.run([work / "dev"], cwd=work, check=True)


def test_neon(compiler, work):
    # Exercise high bytes, unaligned data, wrapping versus widening sums,
    # and a vector that must remain live past the first store.
    (work / "lanes.cpp").write_text((work / "lanes.c").read_text())
    for name in ("lanes.c", "lanes.cpp"):
        check(compiler, work, [name], 1, "")
        subprocess.run([compiler, "-O0", "-w", name, "-o", "debug"], cwd=work, check=True)
        subprocess.run([work / "debug"], cwd=work, check=True)


def test_neon_ops(compiler, work):
    sources = ["ops.c", "lane.cpp"]
    check(compiler, work, sources, 2, "365")
    # The templated lane index is part of the FMLA instruction. A header
    # edit must change it without rebuilding the other NEON user.
    header = work / "lane.hpp"
    header.write_text(header.read_text().replace("lane = 3", "lane = 2"))
    check(compiler, work, sources, 1, "218")
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", *sources], cwd=work, text=True)
    body = ir.split("func weighted_sum(", 1)[1].split("\n}", 1)[0]
    assert "Alloca" not in body and "Call " not in body, body
    for lane in ("LANE=4", "LANE=argc", "BYTE_LANE=16", "HALF_LANE=4", "HALF_LANE=argc"):
        result = subprocess.run([compiler, "-fsyntax-only", f"-D{lane}", "ops.c"],
                                cwd=work, text=True, capture_output=True)
        assert result.returncode and "static assertion" in result.stderr, result.stderr
