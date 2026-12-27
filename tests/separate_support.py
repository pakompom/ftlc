import json
import os
import subprocess


def check(compiler, work, sources, compiled, expected, expected_err=""):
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


def check_native_calls(compiler, work, header, library, client):
    # Compile the other side independently. An FTLC caller and callee could
    # agree with each other while both disagree with Apple's calling ABI.
    (work / "calls.h").write_text(header)
    (work / "library.c").write_text(library)
    subprocess.run(["clang", "-O2", "-dynamiclib", "library.c", "-o", work / "libcalls.dylib"],
                   cwd=work, check=True)
    for source in ("client.c", "client.cpp"):
        (work / source).write_text(client)
        for args in (["-O0"], ["--separate", "-O3"]):
            subprocess.run([compiler, *args, source, "-L.", "-lcalls", "-o", "app"],
                           cwd=work, check=True)
            subprocess.run([work / "app"], cwd=work, check=True)
