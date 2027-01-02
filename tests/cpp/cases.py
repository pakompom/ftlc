import subprocess

from separate_support import Program, check


test_direct_init_with_casts = Program("casts.cpp")
test_braced_constructor = Program("-std=c++20", "construct.cpp")
test_conditional_base = Program("-std=c++20", "choose.cpp")
test_await_operators = Program("-std=c++20", "await.cpp")
test_coroutine_move = Program("-std=c++20", "move.cpp")
test_dynamic_typeid = Program("types.cpp")
test_virtuals = Program("main.cpp", "make.cpp", expected="destroyed\n")
test_variadic_virtual = Program("-O0", "call.cpp", "main.cpp")
test_function_values = Program("-std=c++20", "values.cpp")
test_erased_results = Program("calls.cpp")
test_function_forward = Program("main.cpp", "invoke.cpp")
test_probed_vtable = Program("table.cpp")
test_library_base_rank = Program("rank.cpp")
test_inherited_library_members = Program("lookup.cpp")
test_container_iterators = Program("-std=c++23", "main.cpp", "read.cpp")
test_string_search = Program("search.cpp")
test_quoted = Program("-std=c++20", "quoted.cpp")
test_flat_deduction = Program("-std=c++23", "flat.cpp")
test_block_type_hides_member = Program("shadow.cpp")
test_friend_order = Program("first.cpp", "main.cpp")
test_rewritten_equality = Program("-std=c++23", "compare.cpp")
test_signed_record = Program("main.cpp", "compare.cpp")
test_operator_candidates = Program("-std=c++20", "rank.cpp")
test_enum_conversion = Program("-std=c++23", "compare.cpp")
test_unnamed_global = Program("-std=c++20", "import.cpp", "lookup.cpp")
test_template_own_name = Program("name.cpp")
test_const_member_write = Program("write.cpp")
test_nested_init = Program("-std=c++23", "init.cpp", "inherit.cpp")
test_list_move = Program("-std=c++20", "move.cpp")
test_static_callback = Program("main.cpp")
test_pending_cleanup = Program("cleanup.cpp", "main.cpp")
test_wide_rows = Program("rows.cpp")
test_assignment_order = Program("assign.cpp", expected="- row - -\n" * 2 + "- pair - -\n1 - row - -\n- - comma -\nabde\n")
test_assignment_cleanup = Program("main.cpp")
test_namespace_visibility = Program("provider.cpp", "main.cpp")
test_using_point = Program("point.cpp")
test_member_address = Program("main.cpp", "invoke.cpp")
test_imported_operator = Program("first.cpp", "main.cpp")
test_shared_overloads = Program("first.cpp", "local.cpp", "main.cpp")
test_imported_algorithm = Program("math.cpp", "main.cpp", "source.c")
test_implicit_virtual = Program("first.cpp", "main.cpp", "width.c")
test_header_overloads = Program("left.cpp", "main.cpp", "check.c")
test_header_guard_cycle = Program("first.cpp", "main.cpp")
test_header_relocations = Program("first.cpp", "main.cpp")
test_header_using = Program("first.cpp", "main.cpp")
test_mixed_header = Program("first.cpp", "second.cpp", "main.cpp", "load.c")
test_mixed_template_members = Program("main.cpp", "body.cpp", "other.c")
test_typedef_linkage = Program("impl.cpp", "main.cpp")
test_typedef_declarators = Program("types.cpp")


def test_goto_scope(compiler, work):
    check(compiler, work, ["-std=c++26", "scope.cpp"], 1, "")
    result = subprocess.run([compiler, "-fsyntax-only", "invalid.cpp"], cwd=work, text=True, capture_output=True)
    assert result.returncode, result
    for label, name in (("label 'next'", "value"), ("label 'again'", "value"), ("label 'end'", "first"), ("case label", "item")):
        assert f"jump to {label} crosses initialization of '{name}'" in result.stderr, result.stderr


def test_recursive_loop(compiler, work):
    check(compiler, work, ["walk.cpp"], 1, "")
    # An exception edge must survive unrolling each child call.
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "walk.cpp"], cwd=work, text=True)
    walk = ir.split("func walk(", 1)[1].split("\n}", 1)[0]
    assert walk.count("Call @walk ") == 4, walk


def test_callbacks(compiler, work):
    # A signal-only unit and a pthread unit must share the right runtime state.
    # snprintf must not capture the printf from the other translation unit.
    header = work / "state.h"
    state = work / "state.c"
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
    for level in ("-O0", "-O3"):
        check(compiler, work, [level, "view.cpp", "maker.cpp"], 2, "")
    maker = work / "maker.cpp"
    maker.write_text(maker.read_text().replace("calls = 0", "calls = 3").replace("== 4", "== 7"))
    check(compiler, work, ["-O3", "view.cpp", "maker.cpp"], 1, "")


def test_exceptions(compiler, work):
    # The catch cannot see the derived type, its base offset or its destructor.
    check(compiler, work, ["catch.cpp", "fail.cpp"], 2, "")

    # C linkage fixes the symbol name, but a C++ definition can still
    # throw. Even a discarded pure call must retain that exceptional edge.
    check(compiler, work, ["call.cpp", "api.cpp"], 2, "")


def test_static_addresses(compiler, work):
    # cerr's buffer is a polymorphic function-local static. Its implicit
    # vtable slot and an explicit callback both need a real relocation.
    check(compiler, work, ["-std=c++20", "stream.cpp"], 1, "", "hello\n")
    # Check the same two address kinds before linking. Promote the
    # unchecked-static-assert warning so skipping the call fails the test.
    subprocess.run([compiler, "--cache=off", "-std=c++20", "-O3", "-Werror", "constant.cpp", "-o", "whole"],
                   cwd=work, check=True)
    subprocess.run([work / "whole"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "-std=c++20", "-O3", "-Werror", "-c", "constant.cpp", "-o", "constant.o"],
                   cwd=work, check=True)
    subprocess.run([compiler, "--separate", "constant.o", "-o", "test"], cwd=work, check=True)
    subprocess.run([work / "test"], cwd=work, check=True)
