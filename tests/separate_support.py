import json
import platform
import subprocess
import sys

arm64 = platform.machine() in ("aarch64", "arm64")
macos = sys.platform == "darwin"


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
        result = subprocess.run([work / output], cwd=work, text=True, capture_output=True)
        assert (result.returncode, result.stdout, result.stderr) == (0, expected, expected_err), (cmd, result)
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
