import shutil
import subprocess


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
test_aggregate = check_native_calls
test_vector_call = check_native_calls
test_small_vectors = check_native_calls
