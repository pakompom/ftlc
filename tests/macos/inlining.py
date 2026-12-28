from separate_support import check, disassembly


def test_local_result(compiler, work):
    check(compiler, work, ["-g", "transform.cpp"], 1, "")
    for executable in ("whole", "linked"):
        asm = disassembly(work, executable, "rotate")
        # Two inputs of nine floats each. Pairs or SIMD can use fewer loads.
        assert "\tbl\t" not in asm and 0 < asm.count("\tld") <= 18, asm
