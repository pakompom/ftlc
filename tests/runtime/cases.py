import subprocess

from separate_support import Program, arm64, check, disassembly, long_case, macos, system_library


test_static_order = Program("during.cpp", "between.cpp", expected="+1 +2 top -2 +3 late -3 between -1 ")
test_static_cleanup = Program("cleanup.cpp", expected="1 2 ")
test_private_prelude_name = Program("order.cpp", "main.cpp")
test_ftl_libraries = Program("-std=c++23", "json.cpp", "pack.cpp")
test_sha256_header = Program("digest.cpp")


def test_map_node_layout(compiler, work):
    (work / "read.cpp").write_text("""
#include <map>
int read_value(const std::map<int, int>& m) { return m.begin()->second; }
""")
    (work / "main.cpp").write_text("""
#include <map>
int read_value(const std::map<int, int>&);
int main() {
    std::map<int, int> m{{7, 42}};
    return read_value(m) != 42;
}
""")
    for reader, owner in [("-O0", "-O3"), ("-O3", "-O0")]:
        subprocess.run([compiler, "--separate", reader, "-c", "read.cpp", "-o", "read.o"], cwd=work, check=True)
        check(compiler, work, [owner, "main.cpp", "read.o"], 1, "")


def test_demand_library_names(compiler, work):
    # A container hook and a separately gated stream operation can appear
    # together even when another frontend has an intrinsic named Flush.
    (work / "main.cpp").write_text(r"""
#include <iostream>
#include <map>
int main() {
    std::map<int, int> values{{1, 42}};
    std::cout << values[1] << '\n' << std::flush;
}
""")
    check(compiler, work, ["main.cpp"], 1, "42\n")


def test_view_equality(compiler, work):
    check(compiler, work, ["views.cpp"], 1, "")
    # Comparing against a known empty view should require only its peer's length.
    ir = subprocess.check_output([compiler, "-O3", "--emit-ir", "views.cpp"], cwd=work, text=True)
    empty = ir.split("func is_empty(", 1)[1].split("\n}", 1)[0]
    assert "Call @" not in empty, empty


def test_fp_contract(compiler, work):
    # Reuse the output and cache across changes of arithmetic policy.
    check(compiler, work, ["contract.c"], 1, "separate\n")
    fast = ["-ffp-contract=fast", "contract.c"]
    check(compiler, work, fast, 1, "fused\n" if arm64 else "separate\n")
    check(compiler, work, [*fast, "-frounding-math"], 1, "separate\n")


def test_explicit_builtins(compiler, work):
    # A shared library also puts whole-program builds through native object lowering.
    check(compiler, work, ["-g", "client.cpp", "replacements.c", system_library], 2, "")
    if not arm64:
        return
    code = disassembly(work, "test", "main")
    for mnemonic in ("fmadd", "fsqrt", "fabs", "frintm"):
        assert f"\t{mnemonic}\t" in code, code


@long_case
def test_native_builtins(compiler, work):
    flags = ["-g", "-fbuiltin", "ops.c", system_library]
    check(compiler, work, flags, 1, "")
    if arm64:
        code = disassembly(work, "test", "measure")
        assert "\tfabs\t" in code and "\tbl\t" not in code, code
    # Changing the assumption rebuilds the caller. A subsequent replacement
    # must work with that cached object, rebuilding only the new source.
    flags.append("-fno-builtin")
    check(compiler, work, flags, 1, "")
    check(compiler, work, [*flags, "custom.c"], 1, "custom\n")


def test_startup(compiler, work):
    # Interleave priorities across objects. Only the non-main constructor
    # asks for the program name, and it needs it before main starts.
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


def test_thread_offsets(compiler, work):
    check(compiler, work, ["-g", "access.c", "main.c"], 2, "")
    if arm64:
        # A separate object has a signed, link-time TLS displacement.
        # Adjacent accesses can share a thread base and add their own
        # displacements as part of each load/store.
        for symbol, op in (("read_value", "ldr"), ("write_value", "str")):
            code = disassembly(work, "test", symbol)
            assert code.lower().count("tpidr") == 1, code
            assert sum(op in line and "sxtw" in line for line in code.splitlines()) == 2, code
        # A read followed by a write needs each address to survive its
        # first use. Both addresses can still use the same thread base.
        code = disassembly(work, "test", "replace_value")
        assert code.lower().count("tpidr") == 1, code


def test_block_extern(compiler, work):
    # An undefined weak symbol has a null address. The inline reader still needs
    # the definition from the other object, including after a relink.
    (work / "reader.cpp").write_text("""
#include <stdio.h>
inline int read_value() { extern int value; return value; }
int main() {
    extern int optional __attribute__((weak));
    printf("%d\\n", &optional ? optional : read_value());
}
""")
    for extra, rebuilt, value in [("", 2, 17), ("int optional = 23;", 1, 23)]:
        (work / "value.cpp").write_text(f"int value = 17; {extra}\n")
        check(compiler, work, ["reader.cpp", "value.cpp"], rebuilt, f"{value}\n")


def test_weak_function(compiler, work):
    # Only the provider changes. Both the guarded call and the saved address
    # in the cached reader must follow the definition at the current link.
    inputs = ["reader.cpp", "provider.cpp"]
    provider = work / inputs[1]
    provider.write_text("int other;\n")
    check(compiler, work, inputs, 2, "-1 -1\n")
    provider.write_text("int optional(int n) { return n + 2; }\n")
    check(compiler, work, inputs, 1, "42 43\n")
    provider.write_text("int other;\n")
    check(compiler, work, inputs, 1, "-1 -1\n")


def test_thread_stack(compiler, work):
    # A failed initializer can be retried. A destructor can initialize
    # another thread local, which must be popped before older objects.
    trace = "+1 retry +2 -2 +3 -3 -1 "
    check(compiler, work, ["-std=c++20", "tls_stack.cpp", "worker_main.cpp"], 2, "empty " + trace + "joined " + trace)


def test_thread_lifetime(compiler, work):
    # Each worker must initialize the defining unit before its first read,
    # then destroy exactly one of each object before join returns.
    trace = "+1 +2 +3 -3 -2 -1 joined " * 2 + "+4 -4 static\n"
    check(compiler, work, ["-std=c++20", "events.cpp", "worker.cpp"], 2, trace)


def test_runtime_bindings(compiler, work):
    # Reusing printf's runtime helpers must still bind their calls and
    # constants to this program, including the Darwin write import.
    for x, compiled in ((17, 2), (23, 1)):
        (work / "item.c").write_text(f"int value(void) {{ return {x}; }}\n")
        check(compiler, work, ["print.c", "item.c"], compiled, f"item {x:04d} (9)\n")


def test_runtime_asm_names(compiler, work):
    (work / "client.cpp").write_text(r"""
#include <stdio.h>
extern "C" int report(char *, ...) asm("printf");
int main() {
    char format[] = "%d %d\n";
    return report(format, 20, 42) < 0;
}
""")
    check(compiler, work, ["client.cpp", system_library], 1, "20 42\n")
    (work / "custom.c").write_text("int printf(const char *fmt, ...) { return 6; }\n")
    check(compiler, work, ["client.cpp", "custom.c", system_library], 1, "")
