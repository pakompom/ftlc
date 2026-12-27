from separate_support import check


def test_static_order(compiler, work):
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
    check(compiler, work, ["during.cpp", "between.cpp"], 2, "+1 +2 top -2 +3 late -3 between -1 ")


def test_startup(compiler, work):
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
    check(compiler, work, ["first.cpp", "second.cpp"], 2, trace)
    check(compiler, work, ["second.cpp", "first.cpp"], 0, trace)


def test_thread_declarations(compiler, work):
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
        check(compiler, work, ["use.cpp", "definition.cpp"], 2 if decl else 1, "")


def test_thread_stack(compiler, work):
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
    check(compiler, work, ["-std=c++20", "tls_stack.cpp", "worker_main.cpp"], 2, "empty " + trace + "joined " + trace)


def test_thread_lifetime(compiler, work):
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
    check(compiler, work, ["-std=c++20", "events.cpp", "worker.cpp"], 2, trace)


def test_runtime_bindings(compiler, work):
    # Reusing printf's runtime helpers must still bind their calls and
    # constants to this program, including the Darwin write import.
    (work / "print.c").write_text(r"""
#include <stdio.h>
extern int value(void);
int main(void) {
    char text[32];
    int n = snprintf(text, sizeof text, "item %04d", value());
    return n != 9 || printf("%s (%d)\n", text, n) < 0;
}
""")
    for x, compiled in ((17, 2), (23, 1)):
        (work / "item.c").write_text(f"int value(void) {{ return {x}; }}\n")
        check(compiler, work, ["print.c", "item.c"], compiled, f"item {x:04d} (9)\n")
