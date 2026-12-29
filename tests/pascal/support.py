"""Pascal programs run through the whole-program compiler."""

import subprocess


def _sources(work, name, source, files):
    for path, text in (files or {}).items():
        dst = work / path
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_text(text, encoding="utf-8")
    (work / name).write_text(source, encoding="utf-8")


def check(compiler, work, source, expected="", *, name="main.pas", files=None,
          flags=(), args=(), status=0, stderr="", levels=("-O0", "-O3")):
    """Compile each optimization level and check the program's observable result."""
    _sources(work, name, source, files)
    for level in levels:
        cmd = [compiler, level, "-j4", *flags, name, "-o", "app"]
        build = subprocess.run(cmd, cwd=work, capture_output=True, text=True)
        assert build.returncode == 0, (cmd, build.stderr)
        run = subprocess.run([work / "app", *args], cwd=work, text=True, capture_output=True, timeout=10)
        assert (run.returncode, run.stdout, run.stderr) == (status, expected, stderr), (cmd, run)


def reject(compiler, work, source, message, *, name="main.pas", files=None, flags=()):
    """Reject a bad input with a diagnostic instead of crashing the compiler."""
    _sources(work, name, source, files)
    cmd = [compiler, *flags, name]
    build = subprocess.run(cmd, cwd=work, capture_output=True, text=True)
    assert build.returncode == 1 and message in build.stderr, (cmd, build)
