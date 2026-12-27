from separate_support import check


def test_constructor_reference_binding(compiler, work):
    (work / "binding.cpp").write_text("""
template<class T> struct Field {
    T& value;
    Field(T& x) : value(x) {}
};
int pick(const Field<int>& b) { return ++b.value; }
int pick(const Field<float>& b) { return int(b.value); }
int pick(...) { return -1; }
struct ReadOnly { ReadOnly(const int&) {} };
int read(ReadOnly) { return 1; }
int read(...) { return 0; }
// An enum also brings user-defined operators into consideration.
// The built-in shift must survive the same failed constructor probe.
enum Shift { one = 1 };
template<class T> unsigned operator<<(Field<int>, T) { return 0; }
int main() {
    int i = 3;
    float x = 5;
    unsigned n = 6;
    if ((n << one) != 12) return 1;
    // Conversion to int creates a temporary. Only the const reference
    // may bind it, even when the constructor is one step inside a call.
    return pick(i) != 4 || i != 4 || pick(x) != 5 || pick(1.0) != -1 || !read(x);
}
""")
    check(compiler, work, ["binding.cpp"], 1, "")


def test_member_specialization(compiler, work):
    # A caller must neither instantiate the primary's inline body nor
    # require the defining file to contain a call of its own.
    (work / "case.h").write_text("""
template<class T> struct Cell {
    T value;
    int read() const { return 7; }
    void operator=(const T&);
};
template<> int Cell<int>::read() const;
template<> void Cell<int>::operator=(const int&);
template<> inline int Cell<bool>::read() const { return 16; }
""")
    impl = work / "impl.cpp"
    impl.write_text("""
#include "case.h"
template<> int Cell<int>::read() const { return value + 1; }
template<> void Cell<int>::operator=(const int& v) { value = v * 2; }
""")
    (work / "client.cpp").write_text("""
#include "case.h"
#include <cstdio>
int main() {
    Cell<int> c{0};
    c = 20;
    printf("%d %d %d\\n", c.read(), Cell<char>{}.read(), Cell<bool>{}.read());
}
""")
    files = ["client.cpp", "impl.cpp"]
    check(compiler, work, files, 2, "41 7 16\n")
    check(compiler, work, files[::-1], 0, "41 7 16\n")
    impl.write_text(impl.read_text().replace("value + 1", "value + 3"))
    check(compiler, work, files, 1, "43 7 16\n")


def test_header_callback(compiler, work):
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
    check(compiler, work, sources, 2, "")


def test_header_static_template(compiler, work):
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
    check(compiler, work, sources, 2, "")


def test_lambda_variables(compiler, work):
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
    check(compiler, work, sources, 2, "")


def test_repeated_template(compiler, work):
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
    check(compiler, work, sources, 2, "")
    # Seeing the second declaration in a header must preserve that identity.
    (work / "tick.h").write_text(definitions)
    second = work / "tick2.cpp"
    second.write_text(second.read_text().replace(definitions, '#include "tick.h"\n'))
    check(compiler, work, sources, 1, "")
    check(compiler, work, sources[::-1], 0, "")


def test_header_identity(compiler, work):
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
    check(compiler, work, sources, 2, "")


def test_declaration_owners(compiler, work):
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
        check(compiler, work, [level, "-std=c++20", *files], 3, "")
        check(compiler, work, [level, "-std=c++20", *reversed(files)], 0, "")


def test_template_identity(compiler, work):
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
        check(compiler, work, [level, "-std=c++20", "left.cpp", "right.cpp", "identity.cpp"], 3, "")


def test_member_templates(compiler, work):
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
    check(compiler, work, ["-std=c++20", "plus.cpp", "second.cpp"], 2, "")
