import os
import subprocess

from separate_support import check, launch, macos, only


def cached_builds(compiler, work, args, expected):
    for mode, output in (("--cache", "whole"), ("--separate", "parts")):
        cmd = [compiler, mode, *args, "main.c", "-o", output]
        subprocess.run(cmd, check=True, cwd=work)
        launch(work, output, (expected, "", ""))


def test_include_alias(compiler, work):
    # Initially the alias duplicates an earlier -I, so the first build never
    # probes it. Retargeting it changes the search order without editing a file.
    for folder in ("empty", "config", "defaults"):
        (work / folder).mkdir()
    (work / "defaults/value.h").write_text("#define N 10\n")
    (work / "config/value.h").write_text("#define N 20\n")
    (work / "main.c").write_text("#include <value.h>\nint main(void) { return N; }\n")
    alias = work / "alias"
    for folder, expected in (("empty", 10), ("config", 20)):
        alias.symlink_to(folder)
        cached_builds(compiler, work, ["-Iempty", "-Ialias", "-Idefaults"], expected)
        alias.unlink()


def test_include_argument(compiler, work):
    # The value of -include can itself look like an ignored option.
    (work / "main.c").write_text("int main(void) { return N; }\n")
    for value in (1, 2):
        name = f"-j{value}.h"
        (work / name).write_text(f"#define N {value}\n")
        cached_builds(compiler, work, ["-include", name], value)


def test_cache_verification(compiler, work):
    # The ARM64 runtime implements these calls with compiler intrinsics.
    # Unresolved references to them would prevent the program cache lookup.
    source = work / "main.cpp"
    source.write_text("""
#include <cmath>
int main(int argc, char **) {
    float x = std::fmax(float(argc), 2.5f);
    return int(4 * x + std::fmin(x + 5.0f, 7.0f));
}
""")
    cmd = [compiler, "--cache", "-O3", "-w", source.name, "-o", "app"]
    subprocess.run(cmd, check=True, cwd=work)
    env = dict(os.environ, FTLC_CACHE_VERIFY="full")
    for edit, message in (("", "complete result verified"), ("// comment\n", "same program (verified)")):
        if edit:
            source.write_text(source.read_text() + edit)
        run = subprocess.run(cmd, check=True, cwd=work, env=env, text=True, capture_output=True)
        assert message in run.stderr, run
        launch(work, "app", (17, "", ""))
    if macos:
        cmd[-1] = "renamed"
        subprocess.run(cmd, check=True, cwd=work, env=env)
        launch(work, "renamed", (17, "", ""))


def test_dependency_stdout(compiler, work):
    (work / "n.h").write_text("#define N 42\n")
    (work / "value.c").write_text('#include "n.h"\nint value(void) { return N; }\n')
    for mode in ([], ["--separate"]):
        cmd = [compiler, *mode, "--cache", "-c", "-MMD", "-MF", "-", "value.c"]
        rule = subprocess.check_output(cmd, cwd=work, text=True)
        assert "value.o:" in rule and "n.h" in rule, rule
        assert subprocess.check_output(cmd, cwd=work, text=True) == rule


@only(not macos)
def test_system_includes(compiler, work):
    # Duplicate search paths must not shadow the built-in stdio.h, even
    # when written as a symlink. The source name itself contains ".so.".
    (work / "system").symlink_to("/usr/include")
    (work / "after").mkdir()
    (work / "after/stdio.h").write_text("#error system header was shadowed\n")
    (work / "plugin.so.c").write_text('#include <stdio.h>\nint main(void) { puts("ok"); }\n')
    check(compiler, work, ["-Isystem", "-idirafter", "after", "plugin.so.c"], 1, "ok\n")

    # Ordinary -c replays includes at link time. A link command without
    # -nostdinc must preserve the original source's restricted search.
    (work / "unit.c").write_text("""
#if __has_include(<./stdio.h>)
#error host headers are disabled for this input
#endif
int main(void) { return 0; }
""")
    subprocess.run([compiler, "-nostdinc", "-c", "unit.c"], cwd=work, check=True)
    subprocess.run([compiler, "unit.o", "-o", "app"], cwd=work, check=True)
    subprocess.run(["./app"], cwd=work, check=True)


def test_guarded_includes(compiler, work):
    # The planner sees both branches before the preprocessor chooses one.
    # An edit to a disabled dependency should not invalidate the object.
    (work / "prefix.h").write_text("""
#ifndef __FTLC__
#include "other.h"
#else
#define VALUE 42
#endif
""")
    (work / "main.cpp").write_text('#include "prefix.h"\nint main() { return VALUE != 42; }')
    other = work / "other.h"
    other.write_text("#error inactive\n")
    check(compiler, work, ["main.cpp"], 1, "")
    other.write_text("#include <map>\n#define VALUE std::map<int,int>{{1,42}}[1]\n")
    check(compiler, work, ["main.cpp"], 0, "")
    # Scanning main.cpp can skip the include before it discovers that an
    # earlier header removed the predefined macro. Supply the late STL type.
    (work / "override.h").write_text("#undef __FTLC__\n")
    (work / "prefix.h").write_text('#include "override.h"\n' + (work / "prefix.h").read_text())
    check(compiler, work, ["main.cpp"], 1, "")


def test_guard_replay(compiler, work):
    inputs = ["first.cpp", "main.cpp"]
    check(compiler, work, inputs, 2, "11 11 22\n")
    first = work / "first.cpp"
    first.write_text(first.read_text().replace("MODE 1", "MODE 2"))
    check(compiler, work, inputs, 1, "22 11 22\n")


def test_scanned_lines(compiler, work):
    # Dense newlines exhaust byte-sized counters. Keep the final include
    # unaligned and beyond the first parallel lexer chunk.
    (work / "value.h").write_text("#define VALUE 5\n")
    source = work / "main.cpp"
    for lines in (262147, 262164):
        source.write_text("\n" * lines + '/* #include "unused.h" */\n#include "value.h"\n'
                          '#include <cstdio>\nint main() { printf("%d %d", __LINE__, VALUE); }')
        check(compiler, work, ["main.cpp"], 1, f"{lines + 4} 5")


def test_language_guards(compiler, work):
    # Each source sees the same header through a different language
    # branch. A change to either leaf must rebuild just its reader.
    c, cpp = work / "c.h", work / "cpp.h"
    c.write_text("#define VALUE 11\n")
    cpp.write_text("#define VALUE 22\n")
    inputs = ["part.c", "main.cpp"]
    check(compiler, work, inputs, 2, "11 22")
    c.write_text("#define VALUE 33\n")
    check(compiler, work, inputs, 1, "33 22")
    cpp.write_text("#define VALUE 44\n")
    check(compiler, work, inputs, 1, "33 44")


def test_header_search(compiler, work):
    # A generated header can appear earlier in the search order between
    # builds. Once shadowed, the old header is no longer a dependency.
    for folder in ("generated", "defaults"):
        (work / folder).mkdir()
    fallback = work / "defaults/config.h"
    override = work / "generated/config.h"
    fallback.write_text("#define LIMIT 10\n")
    (work / "limit.c").write_text("#include <config.h>\nint limit(void) { return LIMIT; }")
    (work / "main.c").write_text(r"""
#include <stdio.h>
int limit(void);
int main(void) { printf("%d", limit()); }
""")
    inputs = ["-Igenerated", "-Idefaults", "main.c", "limit.c"]
    check(compiler, work, inputs, 2, "10")
    # A generator can rewrite an unchanged header. Refresh the metadata
    # without rebuilding it, but catch the next edit of the same size.
    fallback.write_text("#define LIMIT 10\n")
    check(compiler, work, inputs, 0, "10")
    fallback.write_text("#define LIMIT 11\n")
    check(compiler, work, inputs, 1, "11")
    override.write_text("#define LIMIT 20\n")
    check(compiler, work, inputs, 1, "20")
    fallback.write_text("#define LIMIT 30\n")
    check(compiler, work, inputs, 0, "20")
    override.unlink()
    check(compiler, work, inputs, 1, "30")


def test_embedded_files(compiler, work):
    # Neither a missing resource nor a failed probe before the selected
    # directory appears in a make depfile. Both affect a cached build.
    for folder in ("first", "second"):
        (work / folder).mkdir()
    args = ["--embed-directory", "first", "--embed-dir=second", "read.cpp", "show.cpp"]
    check(compiler, work, args, 2, "0")
    (work / "second/pixel.bin").write_bytes(b"B")
    check(compiler, work, args, 1, "66")
    (work / "first/pixel.bin").write_bytes(b"A")
    check(compiler, work, args, 1, "65")
    check(compiler, work, args, 0, "65")

    # Ordinary -c stores source. Each object must replay the header with
    # its own search paths, just as a native object does at compile time.
    for flags in ([], ["--separate"]):
        for name, folder in (("read", "first"), ("other", "second")):
            subprocess.run([compiler, *flags, "-c", "-MMD", "--embed-directory", folder, name + ".cpp"],
                           cwd=work, check=True)
            assert folder + "/pixel.bin" in (work / (name + ".d")).read_text()
        subprocess.run([compiler, *flags, "other.o", "read.o", "pair.cpp", "-o", "pair"], cwd=work, check=True)
        subprocess.run([work / "pair"], cwd=work, check=True)
