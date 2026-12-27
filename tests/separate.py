"""Run with python3 tests/separate.py path/to/ftlc on macOS arm64."""
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def check(work, sources, compiled, expected, expected_err=""):
    # Run the same program and check its observable behavior against the
    # same expectation. Keep the two outputs distinct so the control build
    # never invalidates the incremental link being exercised.
    def run(output, *flags, inputs=sources):
        cmd = [compiler, *flags, "-j4", "-O3", "-w", *inputs, "-o", output]
        env = dict(os.environ, FTLC_NOCACHE="0", FTLC_CACHE_DIR=str(work / "cache"))
        build = subprocess.run(cmd, cwd=work, env=env,
                               text=True, stderr=subprocess.PIPE)
        assert build.returncode == 0, (cmd, build.stderr)
        result = subprocess.run([work / output], cwd=work, text=True, capture_output=True)
        assert (result.returncode, result.stdout, result.stderr) == (0, expected, expected_err), (cmd, result)
        return build.stderr

    units = [s for s in sources if s.endswith((".c", ".cpp"))]
    if units:
        run("whole", "--cache=off")
    # A standalone source now has a closed link. Keep exercising the open
    # ABI for the single-file fixtures by crossing an explicit -c boundary.
    if len(units) == 1 and compiled:
        subprocess.run([compiler, "--separate", "-c", "-O3", "-w", *sources, "-o", "unit.o"],
                       cwd=work, check=True)
        run("linked", "--separate", inputs=["unit.o"])
    stats = json.loads(run("test", "--separate", "--time=json"))
    assert stats["compiled"] == compiled, stats
    return stats


def standalone_language(work):
    # Both argv lists contain the same flags in the same order. Only
    # their position relative to the source determines the language.
    (work / "dialect.c").write_text(r"""
#include <stdio.h>
int main(void) {
#ifdef __cplusplus
    puts("C++");
#else
    puts("C");
#endif
}
""")
    check(work, ["-x", "c++", "dialect.c"], 1, "C++\n")
    check(work, ["dialect.c", "-x", "c++"], 1, "C\n")
    # Bundled libraries don't contribute another object. Repeating
    # this invocation should preserve the linked executable.
    args = ["dialect.c", "-lm", "-lpthread"]
    check(work, args, 1, "C\n")
    before = (work / "test").stat()
    check(work, args, 0, "C\n")
    assert (work / "test").stat().st_mtime_ns == before.st_mtime_ns


def embedded_files(work):
    # Neither a missing resource nor a failed probe before the selected
    # directory appears in a make depfile. Both affect a cached build.
    for folder in ("first", "second"):
        (work / folder).mkdir()
    (work / "pixel.h").write_text("""#pragma once
#if __has_embed("pixel.bin")
static unsigned char pixel[] = {
#embed "pixel.bin"
};
#else
static unsigned char pixel[] = {0};
#endif
""")
    (work / "read.cpp").write_text('#include "pixel.h"\nint read_pixel() { return pixel[0]; }')
    (work / "show.cpp").write_text('#include <cstdio>\nint read_pixel(); int main() { printf("%d", read_pixel()); }')
    args = ["--embed-directory", "first", "--embed-dir=second", "read.cpp", "show.cpp"]
    check(work, args, 2, "0")
    (work / "second/pixel.bin").write_bytes(b"B")
    check(work, args, 1, "66")
    (work / "first/pixel.bin").write_bytes(b"A")
    check(work, args, 1, "65")
    check(work, args, 0, "65")

    # Ordinary -c stores source. Each object must replay the header with
    # its own search paths, just as a native object does at compile time.
    (work / "other.cpp").write_text('#include "pixel.h"\nint other() { return pixel[0]; }')
    (work / "pair.cpp").write_text('int read_pixel(), other(); int main() { return read_pixel()!=65 || other()!=66; }')
    for flags in ([], ["--separate"]):
        for name, folder in (("read", "first"), ("other", "second")):
            subprocess.run([compiler, *flags, "-c", "-MMD", "--embed-directory", folder, name + ".cpp"],
                           cwd=work, check=True)
            assert folder + "/pixel.bin" in (work / (name + ".d")).read_text()
        subprocess.run([compiler, *flags, "other.o", "read.o", "pair.cpp", "-o", "pair"], cwd=work, check=True)
        subprocess.run([work / "pair"], cwd=work, check=True)


def assembler_names(work):
    # The C++ declaration keeps its own pointed-to type for overload
    # resolution. Calls, function addresses and data still use the C labels.
    (work / "client.cpp").write_text("""
namespace api {
struct Client { int n; };
extern "C" Client* read_handle(int) __asm__("fetch");
extern int n __asm__("counter");
}
int read(api::Client* p) { return p->n; }
int read(void*) { return -1; }
int main() {
    auto f = &api::read_handle;
    return read(api::read_handle(api::n)) != 16 || read(f(10)) != 17;
}
""")
    (work / "server.c").write_text("""
struct Server { int n; };
int counter = 9;
static struct Server value;
struct Server* fetch(int v) { value.n = v + 7; return &value; }
""")
    sources = ["client.cpp", "server.c"]
    check(work, sources, 2, "")
    check(work, sources[::-1], 0, "")


def libc_replacements(work):
    # The caller can be cached before a replacement exists. Inlining
    # strnlen or inferring that it has no side effects would lose this call.
    (work / "options.cpp").write_text(r"""
#include <getopt.h>
#include <string.h>
int main(int argc, char **argv) {
    if (optind || getopt_long(argc, argv, "", nullptr, nullptr) != 42) return 1;
    return strnlen("abc", 42) != 23 || optind != 7;
}
""")
    body = r"""
#include <getopt.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
int optind = 0;
int getopt_long(int argc, char *const *argv, const char *spec, const struct option *opts, int *index) {
    return 42;
}
size_t strnlen(const char *s, size_t n) { optind = 7; return 23; }
#ifdef __cplusplus
}
#endif
"""
    for impl in ("options_impl.cpp", "options_impl.c"):
        (work / impl).write_text(body)
        sources = ["options.cpp", impl]
        check(work, sources, 2 if impl.endswith(".cpp") else 1, "")
        check(work, sources[::-1], 0, "")
    # The runtime in options.o must not prevent archive extraction.
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "liboptions.a", "options_impl.o"], cwd=work, check=True)
    check(work, ["options.o", "liboptions.a"], 0, "")
    # No function reference to pull this archive member in.
    (work / "reader.c").write_text("#include <getopt.h>\nint main(void) { return optind != 42; }")
    (work / "initial.c").write_text("#include <getopt.h>\nint optind = 42;")
    subprocess.run([compiler, "--separate", "-O3", "-c", "reader.c", "initial.c"], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libinitial.a", "initial.o"], cwd=work, check=True)
    check(work, ["reader.o", "libinitial.a"], 0, "")

    (work / "own.c").write_text(r"""
#include <string.h>
volatile int seen;
size_t strlen(const char *s) { seen = 41; return 0; }
int main(void) { strlen("abc"); return seen != 41; }
""")
    check(work, ["own.c"], 1, "")
    check(work, ["own.c"], 0, "")
    (work / "test").unlink()
    check(work, ["own.c"], 1, "")
    (work / "formats.cpp").write_text(r"""
#include <cstdio>
int main(int argc, char **argv) {
    int n = 0;
    return std::scanf(argv[0], &n) != 5 || std::printf(argv[0], n) != 42;
}
""")
    (work / "formats_impl.c").write_text(r"""
#include <stdio.h>
int printf(const char *s, ...) { return 42; }
int scanf(const char *s, ...) { return 5; }
""")
    formats = ["formats.cpp", "formats_impl.c"]
    check(work, formats, 2, "")


def allocation_replacements(work):
    # No declarations of the replacements are visible in the caller.
    # The array default must delegate to the replaceable scalar operator.
    (work / "allocate.cpp").write_text("""
#include <cstdio>
int calls, drops;
int* volatile saved;
int main() {
    int* p = new int(42);
    saved = p;
    delete p;
    saved = new int[2]{3, 5};
    int n = saved[1];
    delete[] saved;
    std::printf("%d %d %d", calls, drops, n);
}
""")
    (work / "operators.cpp").write_text("""
#include <cstdlib>
extern int calls, drops;
void* operator new(unsigned long n) { ++calls; return std::malloc(n); }
void operator delete(void* p) noexcept { ++drops; std::free(p); }
""")
    sources = ["allocate.cpp", "operators.cpp"]
    check(work, sources, 2, "2 2 5")
    check(work, sources[::-1], 0, "2 2 5")
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libops.a", "operators.o"], cwd=work, check=True)
    check(work, ["allocate.o"], 0, "0 0 5")
    check(work, ["allocate.o", "libops.a"], 0, "2 2 5")

    # A constructor may throw even when allocation uses std::nothrow.
    # Cleanup must use the matching tagged delete in the other unit.
    (work / "allocate.cpp").write_text("""
#include <new>
#include <cstdio>
int calls, drops;
struct Throws { Throws() { throw 7; } };
struct alignas(64) Aligned { Aligned() { throw 9; } };
int main() {
    try { (void)new(std::nothrow) Throws; }
    catch (int n) { std::printf("%d %d %d", calls, drops, n); }
    try { (void)new(std::nothrow) Aligned; }
    catch (int n) { std::printf(" %d %d %d", calls, drops, n); }
    volatile long count = 1L << 62;
    if (new(std::nothrow) int[count]) return 1;
}
""")
    (work / "operators.cpp").write_text("""
#include <new>
#include <cstdlib>
extern int calls, drops;
void* operator new(unsigned long n, const std::nothrow_t&) noexcept { ++calls; return std::malloc(n); }
void operator delete(void* p, const std::nothrow_t&) noexcept { ++drops; std::free(p); }
void* operator new(unsigned long n, std::align_val_t a, const std::nothrow_t&) noexcept {
    calls += 2;
    return std::aligned_alloc((unsigned long)a, n);
}
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { drops += 2; std::free(p); }
""")
    check(work, sources, 2, "1 1 7 3 3 9")


def library_allocator(work):
    # No private FTLC block may reach the replacement free. The caller
    # checks ownership itself so only allocator symbols pull in the archive.
    (work / "client.cpp").write_text("""
#include <cstdio>
#include <cstdlib>
#include <list>
#include <vector>
alignas(64) unsigned char pool[65536];
int foreign;
int* watcher;
int owned(void* p) { return (unsigned long)p - (unsigned long)pool < sizeof(pool); }
__attribute__((noinline)) int grow(int* p, std::vector<double>& v) {
    int before = *p;
    v.push_back(173);
    return *p - before;
}
int main() {
    int node, block;
    {
        std::list<int> values;
        values.push_back(42);
        node = owned(&values.front());
        int* p = (int*)std::calloc(4, sizeof(int));
        if (p && p[3]) return 1;
        block = owned(p);
        std::free(p);
        // A request beyond the heap's alignment may fail, but a successful
        // result must still belong to the allocator that receives free.
        void* wide = std::aligned_alloc(64, 64);
        if (wide && ((unsigned long)wide & 63)) return 3;
        std::free(wide);
    }
    // The allocator can modify data unrelated to the vector header.
    int value = 9;
    std::vector<double> v;
    watcher = &value;
    int changed = grow(&value, v);
    watcher = nullptr;
    if (changed != value - 9) return 2;
    std::printf("%d %d %d %d", node, block, foreign, changed);
}
""")
    (work / "heap.cpp").write_text("""
#include <cstdlib>
extern unsigned char pool[65536];
extern int foreign;
extern int* watcher;
int owned(void*);
extern "C" {
void* take(size_t n) {
    static size_t pos = 16;
    if (n > sizeof(pool) - pos) return nullptr;
    if (watcher) ++*watcher;
    void* p = pool + pos;
    pos += (n + 63) & ~63UL;
    return p;
}
void* malloc(size_t) __attribute__((alias("take")));
void free(void* p) { if (p && !owned(p)) ++foreign; }
}
""")
    sources = ["client.cpp", "heap.cpp"]
    check(work, sources, 2, "1 1 0 1")
    check(work, sources[::-1], 0, "1 1 0 1")
    subprocess.run([compiler, "--separate", "-O3", "-c", *sources], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libheap.a", "heap.o"], cwd=work, check=True)
    check(work, ["client.o"], 0, "0 0 0 0")
    check(work, ["client.o", "libheap.a"], 0, "1 1 0 1")
    (work / "own_calloc.c").write_text("#include <stdlib.h>\nvoid* calloc(size_t n, size_t m) { return 0; }")
    check(work, [*sources, "own_calloc.c"], 1, "1 0 0 1")


def vector_alignment(work):
    # Three 64-byte elements require different allocators. In particular a
    # power-of-two stride does not imply the same alignment requirement.
    (work / "storage.cpp").write_text("""
#include <cstdlib>
alignas(64) static unsigned char pool[64][2112];
static unsigned used;
extern "C" void* malloc(size_t n) {
    return n <= 2048 && used < 64 ? pool[used++] + 16 : nullptr;
}
extern "C" void* aligned_alloc(size_t al, size_t n) {
    if (n > 2048 || al > 64 || used == 64) return nullptr;
    return pool[used++] + (al == 32 ? 32 : 0);
}
extern "C" void free(void*) {}
""")
    (work / "vectors.cpp").write_text("""
#include <vector>
struct Plain { long a[8]; };
struct alignas(32) Half { long a[8]; };
struct alignas(64) Full { long a[8]; };
__attribute__((noinline)) int offset(const void* p) { return (unsigned long)p % 64; }
template<class T> bool test(int expected) {
    std::vector<T> v;
    v.reserve(1);
    if (offset(v.data()) != expected) return false;
    v.push_back({{42}});
    v.resize(32);
    if (offset(v.data()) != expected) return false;
    std::vector<std::vector<T>> nested;
    nested.push_back(v);
    auto copy = nested;
    return offset(copy[0].data()) == expected && copy[0][0].a[0] == 42 && copy[0][31].a[0] == 0;
}
int main() { return !(test<Plain>(16) && test<Half>(32) && test<Full>(0)); }
""")
    check(work, ["vectors.cpp", "storage.cpp"], 2, "")
    check(work, ["storage.cpp", "vectors.cpp"], 0, "")


def container_deallocation(work):
    # A pointer to a private node still associates the user's namespace
    # through its template arguments. Only the explicit call should use ADL.
    (work / "release.cpp").write_text("""
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <unordered_map>
#include <vector>
namespace app {
struct Key { int n = 0; ~Key() {} };
int calls;
template<class T> void free(T* p) { ++calls; std::free(static_cast<void*>(p)); }
}
int main() {
    {
        std::unordered_map<app::Key*, int> m;
        m.reserve(64);
        std::deque<app::Key> d;
        d.emplace_back();
        std::vector<app::Key> v;
        v.resize(3);
        v.resize(32);
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.n < b.n; });
    }
    free(static_cast<app::Key*>(nullptr));
    return app::calls != 1;
}
""")
    check(work, ["release.cpp"], 1, "")


def static_order(work):
    # A callback between objects runs between their destructors, even if a
    # destructor registers a new object and callback while unwinding.
    (work / "during.cpp").write_text(r"""
#include <cstdio>
#include <cstdlib>
int between();
struct Item {
    int id;
    Item(int n) : id(n) { printf("+%d ", n); }
    ~Item() {
        printf("-%d ", id);
        if (id == 2) {
            static Item late(3);
            atexit([] { printf("late "); });
        }
    }
};
Item first(1), second(between());
int main() { atexit([] { printf("top "); }); }
""")
    (work / "between.cpp").write_text(r"""
#include <cstdio>
#include <cstdlib>
int between() { atexit([] { printf("between "); }); return 2; }
""")
    check(work, ["during.cpp", "between.cpp"], 2, "+1 +2 top -2 +3 late -3 between -1 ")


def startup(work):
    # Interleave priorities across objects. Only the non-main constructor
    # asks for the program name, and it needs it before main starts.
    (work / "first.cpp").write_text(r"""
#include <cstdio>
struct Item {
    int id;
    Item(int n) : id(n) { printf("+%d ", n); }
    ~Item() { printf("-%d ", id); }
};
Item third __attribute__((init_priority(103))) (3);
Item first __attribute__((init_priority(101))) (1);
Item last(5);
int main(int argc, char **argv) {
    printf("main ");
    return argc != 1 || !argv[0] || argv[1] != nullptr;
}
""")
    (work / "second.cpp").write_text(r"""
#define _GNU_SOURCE
#include <errno.h>
#include <cstdio>
struct Second {
    Second() {
        if (program_invocation_name && program_invocation_short_name) printf("+2 ");
    }
    ~Second() { printf("-2 "); }
};
Second second __attribute__((init_priority(102)));
__attribute__((constructor(103))) static void fourth() { printf("+4 "); }
__attribute__((constructor)) static void sixth() { printf("+6 "); }
__attribute__((destructor(104))) static void done() { puts("done"); }
""")
    trace = "+1 +2 +3 +4 +5 +6 main -5 -3 -2 -1 done\n"
    check(work, ["first.cpp", "second.cpp"], 2, trace)
    check(work, ["second.cpp", "first.cpp"], 0, trace)


def thread_declarations(work):
    # The first use must run the defining translation unit's initializer
    # even if a declaration is repeated or only visible inside a block.
    (work / "definition.cpp").write_text(r"""
namespace lib {
    int init() { return 17; }
    thread_local int value = init();
}
""")
    for decl, local in [("extern thread_local int value;" * 2, ""), ("", "extern thread_local int value;")]:
        (work / "use.cpp").write_text(f"""
namespace lib {{
    {decl}
    int read() {{ {local} return value; }}
}}
int main() {{ return lib::read() != 17; }}
""")
        check(work, ["use.cpp", "definition.cpp"], 2 if decl else 1, "")


def thread_stack(work):
    # A failed initializer can be retried. A destructor can initialize
    # another thread local, which must be popped before older objects.
    (work / "tls_stack.cpp").write_text(r"""
#include <cstdio>
#include <thread>
struct Last {
    Last() { printf("+3 "); }
    ~Last() { printf("-3 "); }
};
struct Item {
    int id;
    Item(int n) : id(n) {
        if (n < 0) throw n;
        printf("+%d ", n);
    }
    ~Item() {
        printf("-%d ", id);
        if (id == 2) { thread_local Last late; }
    }
};
void use(int n) {
    if (!n) return;
    thread_local Item first(1);
    thread_local Item second(n);
}
void work() {
    try { use(-2); } catch (int) { printf("retry "); }
    use(2);
    use(2);
}
int exercise() {
    std::thread skipped(use, 0);
    skipped.join();
    printf("empty ");
    std::thread t(work);
    t.join();
    printf("joined ");
    work();
    return 0;
}
""")
    trace = "+1 retry +2 -2 +3 -3 -1 "
    (work / "worker_main.cpp").write_text("int exercise(); int main() { return exercise(); }")
    check(work, ["-std=c++20", "tls_stack.cpp", "worker_main.cpp"], 2, "empty " + trace + "joined " + trace)


def thread_lifetime(work):
    # Each worker must initialize the defining unit before its first read,
    # then destroy exactly one of each object before join returns.
    (work / "events.h").write_text(r"""
#include <cstdio>
struct Event {
    int n;
    Event(int id) : n(id) { printf("+%d ", n); }
    ~Event() { printf("-%d ", n); }
};
inline thread_local Event shared(1);
extern thread_local Event outside;
int read_local();
""")
    (work / "events.cpp").write_text(r"""
#include "events.h"
thread_local Event outside(2);
int read_local() {
    thread_local Event local(3);
    return local.n + shared.n;
}
""")
    (work / "worker.cpp").write_text(r"""
#include "events.h"
#include <thread>
void work() {
    if (outside.n != 2 || shared.n != 1 || read_local() != 4 || read_local() != 4) puts("bad read");
}
struct Last { ~Last() { puts("static"); } } last;
int main() {
    for (int i = 0; i < 2; ++i) {
        std::thread t(work);
        t.join();
        printf("joined ");
    }
    thread_local Event local(4);
    return local.n != 4;
}
""")
    trace = "+1 +2 +3 -3 -2 -1 joined " * 2 + "+4 -4 static\n"
    check(work, ["-std=c++20", "events.cpp", "worker.cpp"], 2, trace)


def header_callback(work):
    # An otherwise stateless header function can be used as an identity.
    (work / "callback.h").write_text("""#pragma once
static int get() { return 0; }
template<auto F> int call() { static int n; return F() + ++n; }
""")
    (work / "cb1.cpp").write_text('#include "callback.h"\nint first() { return call<get>(); }')
    (work / "cb2.cpp").write_text("""
#include "callback.h"
int first();
int main() { return first() != 1 || call<get>() != 1; }
""")
    sources = ["cb1.cpp", "cb2.cpp"]
    check(work, sources, 2, "")


def header_static_template(work):
    (work / "counters.h").write_text("""#pragma once
template<class T> static int local(T) { static int n; return ++n; }
template<class T> int shared(T) { static int n; return ++n; }
""")
    (work / "counter1.cpp").write_text("""
#include "counters.h"
bool first() { return local(1) == 1 && local(1) == 2 && shared(1) == 1; }
""")
    (work / "counter2.cpp").write_text("""
#include "counters.h"
bool first();
int main() { return !first() || local(1) != 1 || shared(1) != 2; }
""")
    sources = ["counter1.cpp", "counter2.cpp"]
    check(work, sources, 2, "")


def lambda_variables(work):
    (work / "tags.h").write_text("""#pragma once
template<class T> int tick() { static int n; return ++n; }
inline constexpr auto shared = [] {};
constexpr auto local = [] {};
struct Tags { static inline constexpr auto member = [] {}; };
""")
    (work / "tag1.cpp").write_text("""
auto unrelated = [] {};
#include "tags.h"
bool first() {
    return tick<decltype(shared)>() == 1 && tick<decltype(local)>() == 1 && tick<decltype(Tags::member)>() == 1;
}
""")
    (work / "tag2.cpp").write_text("""
#include "tags.h"
bool first();
int main() {
    return !first() || tick<decltype(shared)>() != 2 || tick<decltype(local)>() != 1 || tick<decltype(Tags::member)>() != 2;
}
""")
    sources = ["tag1.cpp", "tag2.cpp"]
    check(work, sources, 2, "")


def repeated_template(work):
    # The declarations are hidden between source files, but a matching
    # external specialization has one address and one local static.
    definitions = """
template<int N> int tick() { static int n; return ++n; }
template<int N> static int private_tick() { static int n; return ++n; }
using Fn = int (*)();
"""
    (work / "tick1.cpp").write_text(definitions + """
Fn first() { return private_tick<1>() == 1 ? &tick<1> : nullptr; }
""")
    (work / "tick2.cpp").write_text(definitions + """
Fn first();
int main() {
    Fn p = first();
    return p != &tick<1> || p() != 1 || tick<1>() != 2 || private_tick<1>() != 1;
}
""")
    sources = ["tick1.cpp", "tick2.cpp"]
    check(work, sources, 2, "")
    # Seeing the second declaration in a header must preserve that identity.
    (work / "tick.h").write_text(definitions)
    second = work / "tick2.cpp"
    second.write_text(second.read_text().replace(definitions, '#include "tick.h"\n'))
    check(work, sources, 1, "")
    check(work, sources[::-1], 0, "")


def header_identity(work):
    # The first outer.h skips tag.h behind its guard. The second outer.h
    # must still supply a fresh private type and variable.
    (work / "tag.h").write_text("""#pragma once
namespace { struct Tag {}; int local; }
template<class T> int tick() { static int n; return ++n; }
""")
    (work / "outer.h").write_text('#pragma once\n#include "tag.h"\n')
    (work / "first.cpp").write_text("""
#include "tag.h"
#include "outer.h"
bool first() { return ++local == 1 && tick<Tag>() == 1 && tick<int>() == 1; }
""")
    (work / "second.cpp").write_text("""
#include "outer.h"
bool first();
int main() { return !first() || ++local != 1 || tick<Tag>() != 1 || tick<int>() != 2; }
""")
    sources = ["first.cpp", "second.cpp"]
    check(work, sources, 2, "")


def declaration_owners(work):
    # Both files share the inline function, its local class, two different
    # generic lambda operators and the inline variable template. Only the
    # static variable template and the explicit pick<N> argument differ.
    (work / "owners.h").write_text(r"""
template<int *P> int tick() { static int n; return ++n; }
template<auto F> __attribute__((noinline)) int invoke() { return F(); }
struct Foo { template<int N> static int pick() { return N; } };
template<int N> inline constexpr auto shared = [] { static int n; return ++n; };
template<int N> static constexpr auto local = [] { static int n; return ++n; };
inline bool step(int i) {
    static int value;
    struct Counter { int next() { static int n; return ++n; } };
    auto next = []<int N>() { static int n; return ++n; };
    return ++value == i && tick<&value>() == i && Counter{}.next() == i
        && next.template operator()<1>() == i && next.template operator()<2>() == i;
}
""")
    for name, i in [("one", 1), ("two", 2)]:
        (work / f"{name}.cpp").write_text(f"""
#include "owners.h"
bool {name}() {{
    return step({i}) && shared<1>() == {i} && local<1>() == 1
        && invoke<&Foo::pick<{i}>>() == {i};
}}
""")
    (work / "driver.cpp").write_text("bool one(), two(); int main() { return !one() || !two(); }")
    for level in ("-O0", "-O3"):
        files = ["one.cpp", "two.cpp", "driver.cpp"]
        check(work, [level, "-std=c++20", *files], 3, "")
        check(work, [level, "-std=c++20", *reversed(files)], 0, "")


def template_identity(work):
    # Keep a real call at -O3. The same ordinal or spelling in two files
    # must not make private targets or comparator types interchangeable.
    (work / "apply.h").write_text(r"""
#include <algorithm>
template<class F> __attribute__((noinline)) int apply(F f) { return f(); }
template<auto F> __attribute__((noinline)) int call() { return F(); }
struct Caller {
    template<auto F> static __attribute__((noinline)) int run() { return F(); }
};
template<class T> int count() { static int n; return ++n; }
inline int shared() {
    auto tag = [] {};
    return count<decltype(tag)>();
}
""")
    for name, value, compare in (("left", 1, "<"), ("right", 2, ">")):
        (work / (name + ".cpp")).write_text(f"""
#include "apply.h"
namespace {{ struct Hidden {{ int operator()() const {{ return {value}; }} }}; }}
static int target() {{ return {value}; }}
template<class T> static __attribute__((noinline)) int local(T) {{ return {value}; }}
bool {name}() {{
    struct Local {{ int operator()() const {{ return apply([] {{ return {value}; }}); }} }};
    enum class Flag {{ value }};
    int a[] = {{2, 1}};
    std::sort(a, a + 2, [](int x, int y) {{ return x {compare} y; }});
    return count<Flag>() == 1 && a[0] == {value} && apply([] {{ return {value}; }}) == {value}
        && apply(Local{{}}) == {value} && apply(Hidden{{}}) == {value} && local(0) == {value}
        && call<target>() == {value} && call<&target>() == {value} && Caller::run<target>() == {value};
}}
int {name}_count() {{ return shared(); }}
""")
    (work / "identity.cpp").write_text(r"""
// A preceding lambda must not change the identity of shared()'s tag.
int unrelated() { return [] { return 0; }(); }
#include "apply.h"
bool left(), right();
int left_count(), right_count();
int main() {
    if (!left() || !right()) return 1;
    return left_count() != 1 || right_count() != 2 || shared() != 3;
}
""")
    for level in ("-O0", "-Odev", "-O3"):
        check(work, [level, "-std=c++20", "left.cpp", "right.cpp", "identity.cpp"], 3, "")


def member_templates(work):
    # Both files instantiate their first callback with the same type but
    # different targets. Only the two plus specializations share a counter.
    (work / "adapter.h").write_text(r"""
template<auto F> struct Adapter;
template<class R, class T, class... A, R (T::*F)(A...)>
struct Adapter<F> {
    static R bind(T* p, A... args) {
        static int calls;
        return (p->*F)(args...) + ++calls;
    }
};
template<auto F, class T> int make(T* p) { return Adapter<F>::bind(p, 7); }
struct Widget {
    int n = 34;
    int plus(int i) { return n + i; }
    int minus(double i) { return n - 2 * i; }
    int minus(int i) { return n - i; }
};
""")
    (work / "plus.cpp").write_text(r"""
#include "adapter.h"
int first() { Widget w; return make<&Widget::plus>(&w); }
""")
    (work / "second.cpp").write_text(r"""
#include "adapter.h"
int first();
int main() {
    Widget w;
    int x = make<static_cast<int (Widget::*)(int)>(&Widget::minus)>(&w);
    return x != 28 || first() != 42 || make<&Widget::plus>(&w) != 43;
}
""")
    check(work, ["-std=c++20", "plus.cpp", "second.cpp"], 2, "")


def callbacks(work):
    # A signal-only unit and a pthread unit must share the right runtime state.
    # snprintf must not capture the printf from the other translation unit.
    (work / "main.c").write_text(r"""
#include <errno.h>
#include <signal.h>
#include <stdio.h>
extern _Thread_local int state;
extern int (*read_state)(void);
int local(void);
void run(const char *);
int main(int argc, char **argv) {
    char buf[32];
    signal(SIGINT, SIG_IGN);
    snprintf(buf, sizeof buf, "%.2f", argc + 0.25);
    state = 11;
    errno = 41;
    run(buf);
    return state != 11 || errno != 41 || read_state != local;
}
""")
    (work / "run.c").write_text(r"""
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include "state.h"
extern int (*read_state)(void);
static void *worker(void *unused) {
    errno = 99;
    state += STEP;
    return (void *)(long)read_state();
}
void run(const char *s) {
    pthread_t t;
    void *value;
    if (pthread_create(&t, 0, worker, 0) || pthread_join(t, &value)) return;
    printf("%s %.2f %ld %d\n", s, 1.5, (long)value, read_state());
}
""")
    header = work / "state.h"
    header.write_text("extern _Thread_local int state;\n#define STEP 2\n")
    state = work / "state.c"
    state.write_text("""
#include "state.h"
_Thread_local int state = 7;
int local(void) { return state + STEP; }
int (*read_state)(void) = local;
""")
    files = ["main.c", "run.c", "state.c"]
    check(work, files, 3, "1.25 1.50 11 13\n")
    output = work / "test"
    before = output.stat().st_mtime_ns
    check(work, files, 0, "1.25 1.50 11 13\n")
    assert output.stat().st_mtime_ns == before
    output.unlink()
    check(work, files, 0, "1.25 1.50 11 13\n")
    check(work, files[::-1], 0, "1.25 1.50 11 13\n")
    state.write_text(state.read_text().replace("= 7", "= 17"))
    check(work, files, 1, "1.25 1.50 21 13\n")
    header.write_text(header.read_text().replace("STEP 2", "STEP 3"))
    check(work, files, 2, "1.25 1.50 23 14\n")


def large_source(work):
    # Reach the large-file policy without generating thousands of test
    # functions. Reorder definitions so surviving code has to bind its
    # global, TLS and call references in the new module.
    padding = "/*" + " " * (4 << 20) + "*/\n"
    unit = work / "generated.c"
    steady = """
extern int adjust(int);
_Thread_local int serial = 10;
int stable(int n) { return adjust(n) + serial++; }
"""
    folded = """
static const int rate = 3;
static const int *const ptr = &rate;
int price(int n) { return n * *ptr; }
"""
    (work / "client.c").write_text(r"""
#include <stdio.h>
int adjust(int x) { return x + 1; }
int price(int), stable(int);
int main(void) {
    int a = stable(1), b = stable(4);
    printf("%d %d %d\n", a, b, price(5));
}
""")
    files = ["generated.c", "client.c"]
    unit.write_text(padding + steady + folded)
    check(work, files, 2, "12 16 15\n")
    unit.write_text(padding + folded.replace("= 3", "= 7") + steady)
    stats = check(work, files, 1, "12 16 35\n")
    assert stats["functions_reused"] and stats["functions_generated"], stats

    # Build systems compile the same unit directly. A timed edit still
    # reuses functions, while --cache can replay both build outputs.
    env = dict(os.environ, FTLC_NOCACHE="0", FTLC_CACHE_DIR=str(work / "cache"))
    def obj(*flags):
        cmd = [compiler, "--separate", "-O3", "-c", "-MMD", "-MF", "generated.d",
               "generated.c", "-o", "generated.o", *flags]
        return subprocess.run(cmd, check=True, cwd=work, env=env, capture_output=True, text=True).stderr
    obj("--cache")
    unit.write_text(padding + steady + folded)
    stats = json.loads(obj("--time=json"))
    assert stats["functions_reused"] and stats["functions_generated"], stats
    assert "functions_reused" not in json.loads(obj("--cache=off", "--time=json"))
    obj("--cache")
    (work / "generated.o").unlink()
    (work / "generated.d").unlink()
    obj("--cache")
    assert "generated.c" in (work / "generated.d").read_text()
    subprocess.run([compiler, "--separate", "generated.o", "client.c", "-o", "client"],
                   check=True, cwd=work, env=env)
    assert subprocess.check_output([work / "client"], text=True) == "12 16 15\n"


def shared_runtime(work):
    # Each initializer grows the same allocation. Only one unit changes on
    # the second build, and every initializer must still run exactly once.
    files = [f"init{i}.c" for i in range(8)]
    for i, path in enumerate(files):
        (work / path).write_text(f"""
#include <stdlib.h>
extern int *values, n;
__attribute__((weak)) int preferred(void) {{ return {i}; }}
__attribute__((constructor)) static void init(void) {{
    values = realloc(values, (n + 1) * sizeof(int));
    values[n++] = {i};
}}
""")
    (work / "sum.c").write_text(r"""
#include <stdlib.h>
#include <stdio.h>
int *values, n;
int preferred(void);
int main(void) {
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += values[i];
    free(values);
    printf("%d %d %d\n", n, sum, preferred());
}
""")
    files.append("sum.c")
    check(work, files, 9, "8 28 0\n")
    # The first weak definition is compiled last on a warm edit.
    one = work / files[0]
    one.write_text(one.read_text().replace("= 0;", "= 10;"))
    check(work, files, 1, "8 38 0\n")
    # A changed link set must run even when all remaining objects are current.
    check(work, files[1:], 0, "7 28 1\n")
    two = work / files[2]
    two.write_text(two.read_text().replace("__attribute__((weak)) ", ""))
    check(work, files[1:], 1, "7 28 2\n")


def archives(work):
    # The first member is required only by the second. The third member's
    # constructor must stay out of the executable.
    (work / "root.c").write_text("int value(void); int main(void) { return value() != 42; }")
    (work / "leaf.c").write_text("int base = 41;")
    (work / "middle.c").write_text("extern int base; int value(void) { return base + 1; }")
    (work / "unused.c").write_text("extern int base; __attribute__((constructor)) void init(void) { base = 0; }")
    subprocess.run([compiler, "--separate", "-c", "root.c", "leaf.c", "middle.c", "unused.c"], cwd=work, check=True)
    subprocess.run(["ar", "rcs", "libtest.a", "leaf.o", "middle.o", "unused.o"], cwd=work, check=True)
    check(work, ["root.o", "-L.", "-ltest"], 0, "")


def covariant(work):
    # A virtual call through either base needs an adjusted result. Calls
    # through Maker preserve D*, and the next virtual slot must stay valid.
    (work / "view.h").write_text(r"""
struct R { int right; };
struct Factory { virtual R* get(bool) = 0; virtual R& ref() = 0; };
struct Other { virtual R* get(bool) = 0; };
bool check(Factory*, Other*, R*);
""")
    (work / "view.cpp").write_text(r"""
#include "view.h"
bool check(Factory* f, Other* o, R* p) {
    return f->get(true) == p && !f->get(false) && &f->ref() == p && o->get(true) == p;
}
""")
    (work / "maker.cpp").write_text(r"""
#include "view.h"
struct L { int left; };
struct D : L, R {};
struct Maker : Factory, Other {
    D d;
    int calls = 0;
    D* get(bool ok) override { ++calls; return ok ? &d : nullptr; }
    D& ref() override { return d; }
    virtual int count() { return calls; }
};
__attribute__((noinline)) bool direct(Maker* m) {
    return m->get(true) == &m->d && &m->ref() == &m->d && m->count() == 4;
}
int main() {
    Maker m;
    if (!check(&m, &m, &m.d)) return 1;
    return !direct(&m);
}
""")
    for level in ("-O0", "-O3"):
        check(work, [level, "view.cpp", "maker.cpp"], 2, "")
    maker = work / "maker.cpp"
    maker.write_text(maker.read_text().replace("calls = 0", "calls = 3").replace("== 4", "== 7"))
    check(work, ["-O3", "view.cpp", "maker.cpp"], 1, "")


def virtuals(work):
    (work / "base.hpp").write_text("""
struct Base { virtual int get() = 0; virtual ~Base() {} };
struct Other { virtual int times(int) = 0; };
Base *make();
""")
    (work / "make.cpp").write_text("""
#include "base.hpp"
#include <cstdio>
struct Hidden : Base, Other {
    int x = 7;
    int get() override { return x; }
    int times(int y) override { return x * y; }
    ~Hidden() override { puts("destroyed"); }
};
Base *make() { return new Hidden; }
""")
    (work / "main.cpp").write_text("""
#include "base.hpp"
int main() {
    Base *p = make();
    Other *q = dynamic_cast<Other *>(p);
    if (!q || p->get() != 7 || q->times(5) != 35 || dynamic_cast<void *>(q) != p) return 1;
    delete p;
}
""")
    check(work, ["main.cpp", "make.cpp"], 2, "destroyed\n")


def exceptions(work):
    # The catch cannot see the derived type, its base offset or its destructor.
    (work / "error.hpp").write_text("struct Error { int code; }; extern int cleaned; void fail();\n")
    (work / "fail.cpp").write_text("""
#include "error.hpp"
int cleaned;
struct Prefix { long x; };
struct Hidden : Prefix, Error {
    Hidden() { x = 3; code = 41; }
    ~Hidden() { ++cleaned; }
};
void fail() { throw Hidden{}; }
""")
    (work / "catch.cpp").write_text("""
#include "error.hpp"
int main() {
    int before = -1;
    try { try { fail(); } catch (...) { throw; } }
    catch (const Error& e) {
        if (e.code != 41) return 1;
        before = cleaned;
    }
    return before < 0 || cleaned != before + 1;
}
""")
    check(work, ["catch.cpp", "fail.cpp"], 2, "")

    # C linkage fixes the symbol name, but a C++ definition can still
    # throw. Even a discarded pure call must retain that exceptional edge.
    (work / "api.hpp").write_text('extern "C" __attribute__((pure, noinline)) int maybe(int);\n')
    (work / "api.cpp").write_text("""
#include "api.hpp"
int maybe(int n) { if (n < 0) throw 13; return n; }
""")
    (work / "call.cpp").write_text("""
#include "api.hpp"
int main(int argc, char**) {
    try { maybe(-argc); }
    catch (int n) { return n != 13; }
    return 3;
}
""")
    check(work, ["call.cpp", "api.cpp"], 2, "")


def function_values(work):
    # All six arguments designate the same function and therefore share
    # a single specialization and local static, even via a constexpr load.
    (work / "values.cpp").write_text(r"""
constexpr int inc(int x) { return x + 1; }
constexpr auto alias = &inc;
constexpr auto select() { return alias; }
constexpr int (*table[])(int) = { inc };
template<auto F = select()> int call() { static int n; return ++n + F(40); }
int main() {
    return call<inc>() != 42 || call<&inc>() != 43 || call<alias>() != 44
        || call<select()>() != 45 || call<table[0]>() != 46 || call<>() != 47;
}
""")
    check(work, ["-std=c++20", "values.cpp"], 1, "")


def static_addresses(work):
    # cerr's buffer is a polymorphic function-local static. Its implicit
    # vtable slot and an explicit callback both need a real relocation.
    (work / "stream.cpp").write_text(r"""
#include <iostream>
int add(int n) { return n + 1; }
struct Handler {
    int (*fn)(int);
    constexpr Handler() : fn(add) {}
};
int main() {
    std::cerr << "hello\n";
    static Handler h;
    return h.fn != add || h.fn(41) != 42;
}
""")
    check(work, ["-std=c++20", "stream.cpp"], 1, "", "hello\n")
    # Check the same two address kinds before linking. Promote the
    # unchecked-static-assert warning so skipping the call fails the test.
    (work / "constant.cpp").write_text("""
struct L { int left; };
struct R { int right; };
struct D : L, R {};
struct Base { virtual constexpr R* get(bool) = 0; virtual constexpr R& ref() = 0; };
struct Derived : Base {
    D d{{7}, {41}};
    constexpr D* get(bool yes) override { return yes ? &d : nullptr; }
    constexpr D& ref() override { return d; }
};
constexpr int inc(int n) { return n + 1; }
constexpr bool run(Base& obj, int (*f)(int)) {
    return !obj.get(false) && f(obj.get(true)->right) == 42 && obj.ref().right == 41;
}
constexpr bool test() { Derived d; return run(d, inc); }
static_assert(test());
int main() { return !test(); }
""")
    subprocess.run([compiler, "--cache=off", "-std=c++20", "-O3", "-Werror", "constant.cpp", "-o", "whole"],
                   cwd=work, check=True)
    subprocess.run([work / "whole"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "-std=c++20", "-O3", "-Werror", "-c", "constant.cpp", "-o", "constant.o"],
                   cwd=work, check=True)
    subprocess.run([compiler, "--separate", "constant.o", "-o", "test"], cwd=work, check=True)
    subprocess.run([work / "test"], cwd=work, check=True)


def live(work):
    # Both inlined callers and callees need the new definition. Change
    # different bodies before a refresh, then recover from a failed edit.
    header = work / "value.h"
    header.write_text("#define VALUE 4\n")
    source = work / "counter.cpp"
    code = """#include <stdio.h>
#include "value.h"
#ifdef VALUE
struct Counter { int n; int read(); };
__attribute__((export_name("leaf_abi"))) int leaf(int x) { return x + VALUE; }
int Counter::read() { return leaf(n) * 2; }
#endif
int main() { printf("%d\\n", Counter{3}.read()); }
"""
    source.write_text(code)
    cmd = [compiler, "-O3", "-w", "--live=counter.cpp", "counter.cpp", "-o", "test"]
    with subprocess.Popen(cmd, cwd=work, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, text=True) as proc:
        def edit(text, expected):
            if text:
                source.write_text(text)
                proc.stdin.write("\n")
                proc.stdin.flush()
            status = proc.stdout.readline()
            if expected is None:
                assert status == "ftlc: 1\n", status
            else:
                assert status == "ftlc: 0\n", status
                assert int(subprocess.check_output([work / "test"])) == expected
        edit(None, 14)
        code = code.replace("x + VALUE", "2 * x + VALUE")
        edit(code, 20)
        code = code.replace("leaf(n) * 2", "leaf(n) * 3")
        edit(code, 30)
        edit(code.replace("leaf(n)", "unknown(n)"), None)
        edit(code, 30)
        header.write_text("#define VALUE 6\n")
        edit(code, 36)
        edit(code.replace("Counter{3}", "Counter{5}"), 48)
        proc.stdin.close()
        assert proc.wait(timeout=5) == 0
        errors = proc.stderr.read()
        assert "3 editable bodies" in errors, errors
        assert "unknown(n)" in errors and "internal compiler error" not in errors, errors


if __name__ == "__main__":
    compiler = Path(sys.argv[1]).resolve()
    with TemporaryDirectory(dir=Path(__file__).resolve().parent) as tmp:
        callbacks(Path(tmp))
        standalone_language(Path(tmp))
        embedded_files(Path(tmp))
        assembler_names(Path(tmp))
        libc_replacements(Path(tmp))
        allocation_replacements(Path(tmp))
        library_allocator(Path(tmp))
        vector_alignment(Path(tmp))
        container_deallocation(Path(tmp))
        static_order(Path(tmp))
        startup(Path(tmp))
        thread_declarations(Path(tmp))
        thread_stack(Path(tmp))
        thread_lifetime(Path(tmp))
        header_callback(Path(tmp))
        header_static_template(Path(tmp))
        lambda_variables(Path(tmp))
        repeated_template(Path(tmp))
        header_identity(Path(tmp))
        declaration_owners(Path(tmp))
        template_identity(Path(tmp))
        member_templates(Path(tmp))
        large_source(Path(tmp))
        shared_runtime(Path(tmp))
        archives(Path(tmp))
        covariant(Path(tmp))
        virtuals(Path(tmp))
        exceptions(Path(tmp))
        function_values(Path(tmp))
        static_addresses(Path(tmp))
        live(Path(tmp))
