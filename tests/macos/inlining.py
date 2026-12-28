from separate_support import check, disassembly


def test_constant_placement(compiler, work):
    # Each early exit uses the same non-immediate multiplier. Its definition
    # must also reach the sibling subtree and the body of the fallback loop.
    cases = "".join(f"if (i == {k}) return (x + {k}) * 1234567u;\n" for k in range(96))
    (work / "chain.c").write_text("""
        __attribute__((noinline)) unsigned lookup(unsigned i, unsigned x) {
            if (i & 128) return x * 1234567u;
            """ + cases + """
            while (i--) x *= 1234567u;
            return x;
        }
        int main(void) {
            unsigned x = 7;
            for (unsigned i = 0; i < 96; ++i)
                if (lookup(i, 7) != (7 + i) * 1234567u) return 1;
            for (int i = 0; i < 96; ++i) x *= 1234567u;
            return lookup(96, 7) != x || lookup(128, 7) != 7 * 1234567u;
        }
    """)
    check(compiler, work, ["chain.c"], 1, "")


def test_local_result(compiler, work):
    check(compiler, work, ["-g", "transform.cpp"], 1, "")
    for executable in ("whole", "linked"):
        asm = disassembly(work, executable, "rotate")
        # Two inputs of nine floats each. Pairs or SIMD can use fewer loads.
        assert "\tbl\t" not in asm and 0 < asm.count("\tld") <= 18, asm
