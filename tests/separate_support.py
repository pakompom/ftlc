import hashlib
import json
import os
import platform
import subprocess
import sys

arm64 = platform.machine() in ("aarch64", "arm64")
macos = sys.platform == "darwin"
system_library = "-lz" if macos else "-ldl"


def only(supported):
    return lambda case: case if supported else None


def long_case(case):
    """Start long chains of dependent launches before ordinary edit tests."""
    case.priority = -1
    return case


class Program:
    """A single build and run in each mode, with an explicit input order."""
    priority = 1

    def __init__(self, *inputs, expected="", expected_err=""):
        self.inputs = inputs
        self.expected = expected
        self.expected_err = expected_err

    def __call__(self, compiler, work):
        check(compiler, work, self.inputs, unit_count(self.inputs), self.expected, self.expected_err)


def unit_count(inputs):
    return sum(s.endswith((".c", ".cpp")) for s in inputs)


def _inputs(work, app):
    """Every file that the program could read, without the build's own."""
    out = {}
    for folder, dirs, files in os.walk(work):
        dirs[:] = [d for d in dirs if not d.endswith(".ftlc") and d != "cache"]
        for name in files:
            path = os.path.join(folder, name)
            if path != str(app):
                with open(path, "rb") as f:
                    out[os.path.relpath(path, work)] = hashlib.sha256(f.read()).hexdigest()
    return out


def launch(work, app, expected, args=()):
    """Run a built program and check its status, output and errors.

    macOS scans each new executable before its first instruction, which takes
    longer than most tests. With --reuse, skip a program if the same bytes with
    the same inputs have passed before. One that changes its files always runs.
    """
    app, record = work / app, None
    results = os.environ.get("PASSED_PROGRAMS")
    if results:
        inputs = _inputs(work, app)
        key = hashlib.sha256(app.read_bytes())
        key.update(repr((args, expected, sorted(inputs.items()))).encode())
        record = os.path.join(results, key.hexdigest())
        if os.path.exists(record):
            return
    run = subprocess.run([app, *args], cwd=work, text=True, capture_output=True, timeout=20)
    assert (run.returncode, run.stdout, run.stderr) == expected, run
    if record and _inputs(work, app) == inputs:
        open(record, "w").close()


def disassembly(work, executable, symbol):
    # -S bypasses native linking. Read the actual -g executable so the check
    # covers the same calls, register conventions and relocations as the run.
    if not macos:
        listing = subprocess.check_output(["objdump", "-d", "--no-show-raw-insn", "--disassemble=" + symbol,
                                           executable], cwd=work, text=True)
        assert f"<{symbol}>:" in listing, listing
        return listing
    listing = subprocess.check_output(["xcrun", "otool", "-tvV", executable], cwd=work, text=True)
    _, found, code = listing.partition(f"\n_{symbol}:\n")
    assert found, f"{symbol} missing from {executable}"
    return code.split("\n_", 1)[0]


def check(compiler, work, sources, compiled, expected, expected_err=""):
    # Run the same program and check its observable behavior against the
    # same expectation. Keep the two outputs distinct so the control build
    # never invalidates the incremental link being exercised.
    def run(output, *flags, inputs=sources):
        cmd = [compiler, *flags, "-j4", "-O3", "-w", *inputs, "-o", output]
        build = subprocess.run(cmd, cwd=work,
                               text=True, stderr=subprocess.PIPE)
        assert build.returncode == 0, (cmd, build.stderr)
        launch(work, output, (0, expected, expected_err))
        return build.stderr

    units = unit_count(sources)
    # A standalone --separate build already runs the whole-program pipeline.
    # Keep an independent control for multiple sources and library links.
    if units > 1 or (units == 1 and any(s.startswith("-l") for s in sources)):
        run("whole", "--cache=off")
    # Exercise the open ABI even for a single source via an explicit object.
    if units == 1 and compiled:
        subprocess.run([compiler, "--separate", "-c", "-O3", "-w", *sources, "-o", "unit.o"],
                       cwd=work, check=True)
        # Preserve library order, search paths and PIE flags at the link.
        run("linked", "--separate", inputs=["unit.o" if s.endswith((".c", ".cpp")) else s for s in sources])
    stats = json.loads(run("test", "--separate", "--time=json"))
    assert stats["compiled"] == compiled, (sources, f"expected {compiled} compiled", stats)
    return stats
