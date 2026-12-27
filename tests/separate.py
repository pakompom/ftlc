"""Run on Apple silicon with python3 -B tests/separate.py build/ftlc [group[.case] ...]."""
from importlib import import_module
import os
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory


groups = ("driver", "memory", "runtime", "templates", "cpp", "macos")
root = Path(__file__).resolve().parent


def cases(group):
    modules = sorted(p.stem for p in root.glob("macos_*.py")) if group == "macos" else ["separate_" + group]
    for module in modules:
        for name, case in vars(import_module(module)).items():
            if name.startswith("test_"):
                yield name[5:], case


def run(compiler, selector):
    group, _, selected = selector.partition(".")
    if group not in groups:
        sys.exit(f"unknown group {group!r}, choose from {', '.join(groups)}")
    tests = dict(cases(group))
    if selected and selected not in tests:
        sys.exit(f"unknown case {selector!r}, choose from {', '.join(tests)}")
    if selected:
        tests = {selected: tests[selected]}
    assert tests, f"no cases found for {group}"
    for name, case in tests.items():
        # Explicit object builds and auxiliary links need the same isolation
        # as the source driver. Only edits in this case may reuse its cache.
        with TemporaryDirectory() as tmp:
            work = Path(tmp).resolve()
            os.environ["FTLC_CACHE_DIR"] = str(work / "cache")
            try:
                case(compiler, work)
            except Exception:
                print(f"FAILED {group}.{name}", file=sys.stderr)
                raise
    print(f"{selector}  {len(tests)} passed", flush=True)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    if not __debug__:
        sys.exit("These tests require Python assertions. Run without -O.")
    compiler = shutil.which(sys.argv[1])
    if not compiler:
        sys.exit(f"compiler not found or not executable: {sys.argv[1]}")
    for key in ("FTLC_CACHE", "FTLC_NOCACHE", "FTLC_CACHE_SIZE", "FTLC_CACHE_VERIFY"):
        os.environ.pop(key, None)
    for selector in sys.argv[2:] or groups:
        run(Path(compiler).resolve(), selector)
