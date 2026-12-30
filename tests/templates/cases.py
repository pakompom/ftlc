import subprocess

from separate_support import Program, check


test_constructor_alias = Program("alias.cpp")
test_constructor_guide = Program("a.cpp", "b.cpp", "c.cpp")
test_constructor_reference_binding = Program("binding.cpp")
test_destructor_id = Program("handle.cpp")
test_auto_variable = Program("-std=c++20", "main.cpp", "other.cpp")
test_concept_names = Program("-std=c++20", "constraint.cpp")
test_copy_constraints = Program("-std=c++20", "copy.cpp")
test_incomplete_pair = Program("-std=c++20", "pair.cpp")
test_nested_return = Program("-std=c++20", "range.cpp")
test_subobject_names = Program("-std=c++20", "names.cpp")
test_reverse_iterator = Program("-std=c++23", "reverse.cpp")
test_header_callback = Program("cb1.cpp", "cb2.cpp")
test_static_callback = Program("callbacks.cpp")
test_unnamed_overloads = Program("impl.cpp", "main.cpp")
test_header_static_template = Program("counter1.cpp", "counter2.cpp")
test_private_templates = Program("one.cpp", "two.cpp", "extra.c")
test_lambda_variables = Program("tag1.cpp", "tag2.cpp")
test_header_identity = Program("first.cpp", "second.cpp")
test_member_templates = Program("-std=c++20", "plus.cpp", "second.cpp")
test_qualified_instantiation = Program("-Os", "impl.cpp", "client.cpp")


def test_member_specialization(compiler, work):
    # A caller must neither instantiate the primary's inline body nor
    # require the defining file to contain a call of its own.
    impl = work / "impl.cpp"
    files = ["client.cpp", "impl.cpp"]
    check(compiler, work, files, 2, "41 7 16\n")
    check(compiler, work, files[::-1], 0, "41 7 16\n")
    impl.write_text(impl.read_text().replace("value + 1", "value + 3"))
    check(compiler, work, files, 1, "43 7 16\n")


def test_repeated_template(compiler, work):
    # The declarations are hidden between source files, but a matching
    # external specialization has one address and one local static.
    definitions = """
template<int N> int tick() noexcept(N == 2) { static int n; return ++n; }
template<int N> static int private_tick() { static int n; return ++n; }
using Fn = int (*)();
"""
    (work / "tick1.cpp").write_text(definitions + """
static_assert(!noexcept(tick<1>()));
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


def test_declaration_owners(compiler, work):
    # Both files share the inline function, its local class, two different
    # generic lambda operators and the inline variable template. Only the
    # static variable template and the explicit pick<N> argument differ.
    for level in ("-O0", "-O3"):
        files = ["one.cpp", "two.cpp", "driver.cpp"]
        check(compiler, work, [level, "-std=c++20", *files], 3, "")
        check(compiler, work, [level, "-std=c++20", *reversed(files)], 0, "")


def test_template_identity(compiler, work):
    # Keep a real call at -O3. The same ordinal or spelling in two files
    # must not make private targets or comparator types interchangeable.
    for level in ("-O0", "-Odev", "-O3"):
        check(compiler, work, [level, "-std=c++20", "left.cpp", "right.cpp", "identity.cpp"], 3, "")


def test_noexcept_overload(compiler, work):
    check(compiler, work, ["-std=c++20", "dispatch.cpp"], 1, "")
    bad = subprocess.run([compiler, "-std=c++20", "cycle.cpp"], cwd=work, text=True, capture_output=True)
    assert bad.returncode and "depends on itself" in bad.stderr, bad
