import shutil
import subprocess

from separate_support import long_case


@long_case
def check_native_calls(compiler, work):
    # Compile the other side independently. An FTLC caller and callee could
    # agree with each other while both disagree with Apple's calling ABI.
    subprocess.run(["clang", "-O2", "-dynamiclib", "library.c", "-o", work / "libcalls.dylib"],
                   cwd=work, check=True)
    shutil.copyfile(work / "client.c", work / "client.cpp")
    for source in ("client.c", "client.cpp"):
        for args in (["-O0"], ["-O3"], ["--separate", "-O0"], ["--separate", "-O3"]):
            subprocess.run([compiler, *args, source, "-L.", "-lcalls", "-o", "app"],
                           cwd=work, check=True)
            subprocess.run([work / "app"], cwd=work, check=True)


test_calls = check_native_calls
test_vector_call = check_native_calls
test_small_vectors = check_native_calls


@long_case
def test_aggregate(compiler, work):
    check_native_calls(compiler, work)
    # No stack scratch for unpacking the first word or packing the partial one.
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "client.c", "-L.", "-lcalls"],
                                 cwd=work, text=True)
    mix = ir.split("func mix(", 1)[1].split("\n}", 1)[0]
    assert "Alloca" not in mix, mix
