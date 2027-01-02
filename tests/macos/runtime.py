import subprocess

from separate_support import Program, disassembly


test_thread_info = Program("thread.c")
test_system_memory = Program("memory.cpp")


def test_tls_checks(compiler, work):
    # Each call can throw. The address of the flag is stable across all
    # three calls, but its value has to be read again after every call.
    subprocess.run([compiler, "--separate", "-O3", "-g", "main.cpp", "step.cpp", "-o", "test"],
                   cwd=work, check=True)
    subprocess.run(["./test"], cwd=work, check=True)
    code = disassembly(work, "test", "gather")
    assert code.lower().count("tpidrro_el0") <= 1, code


def test_runtime(compiler, work):
    def run(*cmd):
        subprocess.run(cmd, cwd=work, check=True, timeout=30)

    # libpthread creates the workers, so none goes through FTLC's thread
    # trampoline. A second callback on the same thread must retain its state.
    # A three-word return value exercises the indirect result pointer in
    # x8 as well as both argument register banks on the initial call.
    run("clang", "-O2", "-dynamiclib", "native.c", "-o", "libnative.dylib")
    for level in ("-O0", "-O3"):
        run(compiler, "--separate", level, "main.cpp", "callback.cpp", "-o", "test")
        run("./test")
    run(compiler, "-O3", "main.cpp", "callback.cpp", "-o", "whole")
    run("./whole")


def test_exclusive_rename(compiler, work):
    (work / "a").write_text("first")
    (work / "b").write_text("second")
    subprocess.run([compiler, "--separate", "-O3", "file.c", "-o", "file"], cwd=work, check=True)
    subprocess.run(["./file"], cwd=work, check=True)
    assert (work / "b").read_text() == "second" and (work / "c").read_text() == "first"


def test_retry_error(compiler, work):
    # Some media APIs return -EAGAIN directly. They bypass the syscall
    # adapter, so its errno, the public constants and std::errc must agree.
    subprocess.run(["clang", "-dynamiclib", "retry.c", "-o", "libretry.dylib"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "client.cpp", "-L.", "-lretry", "-o", "test"], cwd=work, check=True)
    subprocess.run(["./test"], cwd=work, check=True, timeout=5)


def test_local_address(compiler, work):
    # No -l option or dlsym call to select native addresses for us.
    subprocess.run([compiler, "app.c", "-o", "app"], cwd=work, check=True)
    subprocess.run(["./app"], cwd=work, check=True)


def test_library_shutdown(compiler, work):
    # Returning from main must let dyld finish its own libraries. Buffered
    # native stdio and atexit handlers are separate from FTLC's lists.
    subprocess.run(["clang", "-dynamiclib", "native.c", "-o", "libnative.dylib"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "main.c", "-L.", "-lnative", "-o", "test"], cwd=work, check=True)
    for args, expected in (([], b"start done"), (["immediate"], b"")):
        result = subprocess.run(["./test", *args], cwd=work, stdout=subprocess.PIPE)
        assert (result.returncode, result.stdout) == (7, expected), result
