import subprocess

from separate_support import check


def test_direct_init_with_casts(compiler, work):
    (work / "casts.cpp").write_text("""
struct Point {
    float x, y;
    Point(float a, float b) : x(a), y(b) {}
};
int square(int x) { return x * x; }
Point map(int (*fn)(int), float y) { return Point(fn(2), y); }
int main() {
    int a = 3;
    Point p(float(square(a) + 1), float(square(a)));
    Point q(float((a << 1) & 7), float((a + 1)));
    // Both of these still declare functions.
    Point map(int (*fn)(int), float y);
    Point map(int (*fn)(int), float ((y)));
    return p.x != 10 || p.y != 9 || q.x != 6 || q.y != 4 || map(square, 5).x != 4;
}
""")
    check(compiler, work, ["casts.cpp"], 1, "")


def test_conditional_base(compiler, work):
    # A constructor accepting Base cannot make the reverse conversion
    # compete with slicing. Put Base second to test the subobject offset.
    (work / "choose.cpp").write_text(r"""
#include <type_traits>
struct Base { int value; };
struct Before { int skip; };
int conversions;
struct Derived : Before, Base {
    Derived() : Before{8}, Base{17} {}
    Derived(Base v) : Before{4}, Base{v} { ++conversions; }
    ~Derived() {}
};
auto choose(Base* b) { return b ? *b : Derived{}; }
auto reverse(bool b) { return b ? Derived{} : Base{21}; }
static_assert(std::is_same_v<decltype(choose(nullptr)), Base>);
static_assert(std::is_same_v<decltype(reverse(true)), Base>);
int main() {
    Base b{41};
    return choose(&b).value != 41 || choose(nullptr).value != 17 ||
           reverse(true).value != 17 || reverse(false).value != 21 || conversions;
}
""")
    check(compiler, work, ["-std=c++20", "choose.cpp"], 1, "")


def test_callbacks(compiler, work):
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
    check(compiler, work, files, 3, "1.25 1.50 11 13\n")
    output = work / "test"
    before = output.stat().st_mtime_ns
    check(compiler, work, files, 0, "1.25 1.50 11 13\n")
    assert output.stat().st_mtime_ns == before
    output.unlink()
    check(compiler, work, files, 0, "1.25 1.50 11 13\n")
    check(compiler, work, files[::-1], 0, "1.25 1.50 11 13\n")
    state.write_text(state.read_text().replace("= 7", "= 17"))
    check(compiler, work, files, 1, "1.25 1.50 21 13\n")
    header.write_text(header.read_text().replace("STEP 2", "STEP 3"))
    check(compiler, work, files, 2, "1.25 1.50 23 14\n")


def test_covariant(compiler, work):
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
        check(compiler, work, [level, "view.cpp", "maker.cpp"], 2, "")
    maker = work / "maker.cpp"
    maker.write_text(maker.read_text().replace("calls = 0", "calls = 3").replace("== 4", "== 7"))
    check(compiler, work, ["-O3", "view.cpp", "maker.cpp"], 1, "")


def test_virtuals(compiler, work):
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
    check(compiler, work, ["main.cpp", "make.cpp"], 2, "destroyed\n")


def test_exceptions(compiler, work):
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
    check(compiler, work, ["catch.cpp", "fail.cpp"], 2, "")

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
    check(compiler, work, ["call.cpp", "api.cpp"], 2, "")


def test_function_values(compiler, work):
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
    check(compiler, work, ["-std=c++20", "values.cpp"], 1, "")


def test_static_addresses(compiler, work):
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
    check(compiler, work, ["-std=c++20", "stream.cpp"], 1, "", "hello\n")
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


def test_probed_vtable(compiler, work):
    # make_unique probes the implicit constructor before instantiating it.
    # Both overloads in the cached table must still have real definitions.
    (work / "table.cpp").write_text(r"""
#include <array>
#include <memory>
namespace {
struct Callback {
    virtual int run(int i) { return i+2; }
    virtual int run(int i, int j) { return run(i)+j; }
};
}
struct Owner { std::array<Callback,4> handlers; };
int run(Callback* p) { return p->run(18,22); }
int main() { auto p = std::make_unique<Owner>(); return run(&p->handlers[1]) != 42; }
""")
    check(compiler, work, ["table.cpp"], 1, "")


def test_library_base_rank(compiler, work):
    # The nearer parameter can itself have an indirect library base.
    # Exercise references, pointers and a member competing with a free operator.
    (work / "rank.cpp").write_text("""
#include <string>
#include <vector>
struct Name : std::string {};
struct Path : Name {};
struct Key : Path {};
int pick(const std::string&) { return 1; }
int pick(const Path&) { return 2; }
int ptr(const Path*) { return 3; }
int ptr(const std::string*) { return 4; }
struct Reader { int operator>>(std::string&) { return 5; } };
int operator>>(Reader&, Name&) { return 6; }
struct List : std::vector<int> {};
struct Values : List {};
int pick(List&) { return 7; }
int pick(std::vector<int>&) { return 8; }
int main() {
    Reader in;
    Key k;
    Values v;
    return pick(k) != 2 || ptr(&k) != 3 || (in >> k) != 6 || pick(v) != 7;
}
""")
    check(compiler, work, ["rank.cpp"], 1, "")


def test_inherited_library_members(compiler, work):
    # The qualifier must select List's subobject past Guard, and bypass
    # Values::insert. Check both qualified and unqualified iterator names.
    (work / "lookup.cpp").write_text(r"""
#include <string>
#include <vector>
struct Guard { int sentinel = 41; };
struct List : std::vector<int> {};
struct Values : Guard, List {
    iterator insert(iterator pos, int x);
};
List::iterator Values::insert(iterator pos, int x) { return List::insert(pos, x); }
int read(List::iterator pos) { return *pos; }
struct Text : std::string {};
struct Message : Text {
    void push_back(char v) { Text::push_back(v); }
};
int read(Text::const_iterator pos) { return *pos; }
int main() {
    Values vs;
    vs.push_back(1);
    auto i = vs.insert(vs.begin(), 7);
    Message s;
    s.push_back('Q');
    return vs.size() != 2 || read(i) != 7 || vs[1] != 1 || vs.sentinel != 41 || read(s.begin()) != 'Q';
}
""")
    check(compiler, work, ["lookup.cpp"], 1, "")


def test_block_type_hides_member(compiler, work):
    # With a second base, class lookup used to turn the cast into a call.
    # Leaving the block must expose the actual members again.
    (work / "shadow.cpp").write_text(r"""
struct Data { using Number = int; };
struct Base { int Key(int n) { return n+1; } int Other = 3; };
struct Extra {};
struct View : Base, Extra {
    int read() {
        int n;
        {
            using Key = int;
            using Other = Data;
            Key(x);
            x = Key(3);
            Other::Number y = 2;
            n = x+y;
        }
        return n + Key(1) + Other;
    }
};
int main() { return View().read() != 10; }
""")
    check(compiler, work, ["shadow.cpp"], 1, "")
