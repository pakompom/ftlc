import subprocess


def test_runtime(compiler, work):
    def run(*cmd):
        subprocess.run(cmd, cwd=work, check=True, timeout=30)

    # libpthread creates the workers, so none goes through FTLC's thread
    # trampoline. A second callback on the same thread must retain its state.
    # A three-word return value exercises the indirect result pointer in
    # x8 as well as both argument register banks on the initial call.
    (work / "api.h").write_text(r"""
#pragma once
struct Answer { long value, total, ok; };
typedef struct Answer (*callback)(int, int, double, double);
""")
    (work / "native.c").write_text(r"""
#include <pthread.h>
#include "api.h"
struct Request { callback fn; int ok; };
static void* worker(void* arg) {
    struct Request* r = arg;
    struct Answer a = r->fn(12, 1, 1.5, 2.0), b = r->fn(13, 2, 2.5, 3.0);
    r->ok = a.ok && a.value == 10 && a.total == 11 && b.ok && b.value == 11 && b.total == 13;
    return 0;
}
int invoke(callback fn) {
    struct Request jobs[2] = {{fn, 0}, {fn, 0}};
    pthread_t threads[2];
    for (int i = 0; i < 2; ++i)
        if (pthread_create(&threads[i], 0, worker, jobs+i)) return 0;
    for (int i = 0; i < 2; ++i)
        if (pthread_join(threads[i], 0)) return 0;
    return jobs[0].ok && jobs[1].ok;
}
""")
    (work / "callback.cpp").write_text(r"""
#include <pthread.h>
#include "api.h"
static pthread_key_t key;
static int cpp_done, key_done;
static thread_local int value = 9;
struct Counter {
    int total = 10;
    ~Counter() {
        if (total == 13 && value == 11) __atomic_fetch_add(&cpp_done, 1, __ATOMIC_SEQ_CST);
    }
};
static thread_local Counter count;
static void drop(void* p) {
    if (p == &value && value == 11) __atomic_fetch_add(&key_done, 1, __ATOMIC_SEQ_CST);
}
int prepare() { return pthread_key_create(&key, drop); }
int finish() {
    return !pthread_key_delete(key) && value == 9 && cpp_done == 2 && key_done == 2;
}
Answer visit(int i, int j, double a, double b) {
    int old = value++;
    count.total += j;
    if (j == 1 && pthread_setspecific(key, &value)) return {};
    return {value, count.total, i == old+3 && j == old-8 && a == j+0.5 && b == j+1 &&
                                pthread_self() && pthread_getspecific(key) == &value};
}
""")
    (work / "main.cpp").write_text(r"""
#include <dlfcn.h>
#include "api.h"
#if !defined(RTLD_DEFAULT) || RTLD_GLOBAL != 8 || RTLD_LOCAL != 4 || RTLD_NOLOAD != 16 || RTLD_NODELETE != 128
#error Wrong dlfcn macros
#endif
int prepare(), finish();
Answer visit(int, int, double, double);
int main() {
    if ((long)RTLD_DEFAULT != -2 || (long)RTLD_NEXT != -1 ||
        (long)RTLD_SELF != -3 || (long)RTLD_MAIN_ONLY != -5) return 1;
    if (!dlsym(RTLD_DEFAULT, "getpid") || prepare()) return 2;
    void* h = dlopen("./libnative.dylib", RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!h || dlsym(h, "missing") || !dlerror() || dlerror()) return 3;
    using Invoke = int (*)(callback);
    auto invoke = (Invoke)dlsym(h, "invoke");
    Dl_info info;
    if (!invoke || !dladdr((void*)invoke, &info) || !info.dli_fname) return 4;
    if (!invoke(visit) || !finish()) return 5;
    return dlclose(h);
}
""")
    run("clang", "-O2", "-dynamiclib", "native.c", "-o", "libnative.dylib")
    for level in ("-O0", "-O3"):
        run(compiler, "--separate", level, "main.cpp", "callback.cpp", "-o", "test")
        run("./test")
    run(compiler, "-O3", "main.cpp", "callback.cpp", "-o", "whole")
    run("./whole")


def test_exclusive_rename(compiler, work):
    (work / "a").write_text("first")
    (work / "b").write_text("second")
    (work / "file.c").write_text(r"""
#include <errno.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/stat.h>
_Static_assert(S_IREAD == S_IRUSR && S_IWRITE == S_IWUSR && S_IEXEC == S_IXUSR, "Darwin owner mode aliases");
int main(void) {
    if (renamex_np("a", "b", RENAME_EXCL) != -1 || errno != EEXIST) return 1;
    return renameatx_np(AT_FDCWD, "a", AT_FDCWD, "c", RENAME_EXCL);
}
""")
    subprocess.run([compiler, "--separate", "-O3", "file.c", "-o", "file"], cwd=work, check=True)
    subprocess.run(["./file"], cwd=work, check=True)
    assert (work / "b").read_text() == "second" and (work / "c").read_text() == "first"


def test_retry_error(compiler, work):
    # Some media APIs return -EAGAIN directly. They bypass the syscall
    # adapter, so its errno, the public constants and std::errc must agree.
    (work / "retry.c").write_text("""
#include <errno.h>
int retry(void) { return -EAGAIN; }
""")
    (work / "client.cpp").write_text("""
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <pthread.h>
#include <system_error>
#include <unistd.h>
extern "C" int retry();
static_assert(int(std::errc::resource_unavailable_try_again) == EAGAIN);
static_assert(int(std::errc::resource_deadlock_would_occur) == EDEADLK);
int main() {
    int p[2];
    char c;
    if (pipe(p) || fcntl(p[0], F_SETFL, O_NONBLOCK)) return 1;
    if (read(p[0], &c, 1) != -1 || errno != EWOULDBLOCK) return 2;
    if (retry() != -EAGAIN || EAGAIN != EWOULDBLOCK) return 3;
    if (pthread_join(pthread_self(), nullptr) != EDEADLK) return 4;
    if (strcmp(strerrorname_np(EDEADLK), "EDEADLK")) return 5;
    return !strstr(strerror(EAGAIN), "temporarily unavailable");
}
""")
    subprocess.run(["clang", "-dynamiclib", "retry.c", "-o", "libretry.dylib"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "client.cpp", "-L.", "-lretry", "-o", "test"], cwd=work, check=True)
    subprocess.run(["./test"], cwd=work, check=True, timeout=5)


def test_local_address(compiler, work):
    # No -l option or dlsym call to select native addresses for us.
    (work / "app.c").write_text("""
#include <dlfcn.h>
int main(void) {
    Dl_info info;
    return !dladdr((void *)&main, &info) || !info.dli_fname;
}
""")
    subprocess.run([compiler, "app.c", "-o", "app"], cwd=work, check=True)
    subprocess.run(["./app"], cwd=work, check=True)


def test_library_shutdown(compiler, work):
    # Returning from main must let dyld finish its own libraries. Buffered
    # native stdio and atexit handlers are separate from FTLC's lists.
    (work / "native.c").write_text("""
#include <stdio.h>
#include <stdlib.h>
static void finish(void) { fputs("done", stdout); }
void start(void) { fputs("start ", stdout); atexit(finish); }
""")
    (work / "main.c").write_text("""
#include <stdlib.h>
void start(void);
int main(int argc, char **argv) {
    start();
    if (argc > 1) _Exit(7);
    return 7;
}
""")
    subprocess.run(["clang", "-dynamiclib", "native.c", "-o", "libnative.dylib"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "main.c", "-L.", "-lnative", "-o", "test"], cwd=work, check=True)
    for args, expected in (([], b"start done"), (["immediate"], b"")):
        result = subprocess.run(["./test", *args], cwd=work, stdout=subprocess.PIPE)
        assert (result.returncode, result.stdout) == (7, expected), result
