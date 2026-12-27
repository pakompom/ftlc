import subprocess

from separate_support import Program, check


test_shared_indices = Program("index.c")
test_constant_copies = Program("copy.cpp")
test_vector_pairs = Program("pairs.c")
test_libc_varargs = Program("formats.cpp", "formats_impl.c")
test_container_deallocation = Program("release.cpp")


def test_libc_replacements(compiler, work):
    # The caller can be cached before a replacement exists. Inlining
    # strnlen or inferring that it has no side effects would lose this call.
    (work / "options_impl.cpp").write_text((work / "options_impl.c").read_text())
    for impl in ("options_impl.cpp", "options_impl.c"):
        sources = ["options.cpp", impl]
        check(compiler, work, sources, 2 if impl.endswith(".cpp") else 1, "")
        check(compiler, work, sources[::-1], 0, "")
    # The runtime in options.o must not prevent archive extraction.
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "liboptions.a", "options_impl.o"], cwd=work, check=True)
    check(compiler, work, ["options.o", "liboptions.a"], 0, "")


def test_libc_data_archive(compiler, work):
    # No function reference to pull this archive member in.
    subprocess.run([compiler, "--separate", "-O3", "-c", "reader.c", "initial.c"], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libinitial.a", "initial.o"], cwd=work, check=True)
    check(compiler, work, ["reader.o", "libinitial.a"], 0, "")


def test_libc_standalone(compiler, work):
    check(compiler, work, ["own.c"], 1, "")
    check(compiler, work, ["own.c"], 0, "")
    (work / "test").unlink()
    check(compiler, work, ["own.c"], 1, "")


def test_allocation_replacements(compiler, work):
    # No declarations of the replacements are visible in the caller.
    # The array default must delegate to the replaceable scalar operator.
    sources = ["allocate.cpp", "operators.cpp"]
    check(compiler, work, sources, 2, "2 2 5")
    check(compiler, work, sources[::-1], 0, "2 2 5")
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libops.a", "operators.o"], cwd=work, check=True)
    check(compiler, work, ["allocate.o"], 0, "0 0 5")
    check(compiler, work, ["allocate.o", "libops.a"], 0, "2 2 5")

    # A constructor may throw even when allocation uses std::nothrow.
    # Cleanup must use the matching tagged delete in the other unit.
    for name in sources:
        (work / ("nothrow_" + name)).replace(work / name)
    check(compiler, work, sources, 2, "1 1 7 3 3 9")


def test_library_allocator(compiler, work):
    # No private FTLC block may reach the replacement free. The caller
    # checks ownership itself so only allocator symbols pull in the archive.
    sources = ["client.cpp", "heap.cpp"]
    check(compiler, work, sources, 2, "1 1 0 1")
    check(compiler, work, sources[::-1], 0, "1 1 0 1")
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libheap.a", "heap.o"], cwd=work, check=True)
    check(compiler, work, ["client.o"], 0, "0 0 0 0")
    check(compiler, work, ["client.o", "libheap.a"], 0, "1 1 0 1")
    (work / "own_calloc.c").write_text("#include <stdlib.h>\nvoid* calloc(size_t n, size_t m) { return 0; }")
    check(compiler, work, [*sources, "own_calloc.c"], 1, "1 0 0 1")


def test_vector_alignment(compiler, work):
    # Three 64-byte elements require different allocators. In particular a
    # power-of-two stride does not imply the same alignment requirement.
    check(compiler, work, ["vectors.cpp", "storage.cpp"], 2, "")
    check(compiler, work, ["storage.cpp", "vectors.cpp"], 0, "")


def test_neon(compiler, work):
    # Exercise high bytes, unaligned data, wrapping versus widening sums,
    # and a vector that must remain live past the first store.
    (work / "lanes.cpp").write_text((work / "lanes.c").read_text())
    for name in ("lanes.c", "lanes.cpp"):
        check(compiler, work, [name], 1, "")
        subprocess.run([compiler, "-O0", "-w", name, "-o", "debug"], cwd=work, check=True)
        subprocess.run([work / "debug"], cwd=work, check=True)
