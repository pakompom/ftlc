"""Pascal programs run through the whole-program compiler."""

import subprocess

from separate_support import launch


def _sources(work, name, source, files):
    for path, text in (files or {}).items():
        dst = work / path
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_text(text, encoding="utf-8")
    (work / name).write_text(source, encoding="utf-8")


def check(compiler, work, source, expected="", *, name="main.pas", files=None,
          flags=(), args=(), status=0, stderr="", levels=("-O3",)):
    """Compile each optimization level and check the program's observable result."""
    _sources(work, name, source, files)
    for level in levels:
        cmd = [compiler, level, "-j4", *flags, name, "-o", "app"]
        build = subprocess.run(cmd, cwd=work, capture_output=True, text=True)
        assert build.returncode == 0, (cmd, build.stderr)
        launch(work, "app", (status, expected, stderr), args)


def reject(compiler, work, source, message, *, name="main.pas", files=None, flags=()):
    """Reject a bad input with a diagnostic instead of crashing the compiler."""
    _sources(work, name, source, files)
    cmd = [compiler, *flags, name]
    # A diagnostic can quote source bytes that aren't valid UTF-8.
    build = subprocess.run(cmd, cwd=work, capture_output=True, text=True, errors="backslashreplace")
    assert build.returncode == 1 and message in build.stderr, (cmd, build)
