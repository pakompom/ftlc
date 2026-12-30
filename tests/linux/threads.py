import subprocess

from separate_support import check


def test_host_threads(compiler, work):
    subprocess.run(["cc", "-shared", "-fPIC", "-pthread", "host.c", "-o", "libworker.so"],
                   cwd=work, check=True)
    flags = ["main.cpp", "callback.cpp", "-L.", "-lworker", "-Wl,-rpath,$ORIGIN", "-ldl"]
    check(compiler, work, flags, 2, "host done\n")


def test_last_host_thread(compiler, work):
    # A library-owned thread can outlive main. Joining main from the
    # library side gives a deterministic order without sleeps.
    (work / "worker.c").write_text("""
#include <pthread.h>
static pthread_t initial;
static void* wait_for_main(void* done) {
    void* result = 0;
    if (!pthread_join(initial, &result) && result == done) *(int*)done = 1;
    return 0;
}
int start(int* done) {
    initial = pthread_self();
    pthread_t t;
    return pthread_create(&t, 0, wait_for_main, done);
}
""")
    (work / "main.cpp").write_text("""
#include <algorithm>
#include <execution>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
extern "C" int start(int*);
static int done;
static void report(void) { if (done) puts("completed"); }
int main(void) {
    setenv("FTLC_THREADS", "2", 1);
    int data[256] = {};
    std::for_each(std::execution::par, data, data + 256, [](int& x) { ++x; });
    if (data[255] != 1 || atexit(report) || start(&done)) return 1;
    pthread_exit(&done);
}
""")
    subprocess.run(["cc", "-shared", "-fPIC", "-pthread", "worker.c", "-o", "libworker.so"],
                   cwd=work, check=True)
    check(compiler, work, ["main.cpp", "-L.", "-lworker", "-Wl,-rpath,$ORIGIN"], 1, "completed\n")


def test_thread_id(compiler, work):
    # A static link supplies its own thread pointer. Keep the alignment in
    # a different unit so the caller cannot guess it when compiling main.
    (work / "tls.cpp").write_text("""
alignas(256) thread_local int n = 7;
int bump() { return n++; }
""")
    (work / "main.cpp").write_text("""
#include <sys/single_threaded.h>
#include <thread>
int bump();
int main() {
    if (!__libc_single_threaded) return 2;
    std::thread::id seen;
    int n = 0;
    std::thread t([&] { seen = std::this_thread::get_id(); n = bump(); });
    auto id = t.get_id();
    t.join();
    return __libc_single_threaded || seen != id || n != 7 || bump() != 7;
}
""")
    check(compiler, work, ["main.cpp", "tls.cpp"], 2, "")
