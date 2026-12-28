import subprocess

from separate_support import check


def test_host_threads(compiler, work):
    subprocess.run(["cc", "-shared", "-fPIC", "-pthread", "host.c", "-o", "libworker.so"],
                   cwd=work, check=True)
    flags = ["main.cpp", "callback.cpp", "-L.", "-lworker", "-Wl,-rpath,$ORIGIN", "-ldl"]
    check(compiler, work, flags, 2, "host done\n")


def test_thread_id(compiler, work):
    # A static link supplies its own thread pointer. Keep the alignment in
    # a different unit so the caller cannot guess it when compiling main.
    (work / "tls.cpp").write_text("""
alignas(256) thread_local int n = 7;
int bump() { return n++; }
""")
    (work / "main.cpp").write_text("""
#include <thread>
int bump();
int main() {
    std::thread::id seen;
    int n = 0;
    std::thread t([&] { seen = std::this_thread::get_id(); n = bump(); });
    auto id = t.get_id();
    t.join();
    return seen != id || n != 7 || bump() != 7;
}
""")
    check(compiler, work, ["main.cpp", "tls.cpp"], 2, "")
