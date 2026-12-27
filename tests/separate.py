"""Run on macOS arm64 with python3 -B tests/separate.py path/to/ftlc [group ...]."""
from importlib import import_module
from pathlib import Path
import sys
from tempfile import TemporaryDirectory


groups = ("driver", "memory", "runtime", "templates", "cpp", "macos")
root = Path(__file__).resolve().parent


def run(compiler, group):
    # Keep every case independent. Only edits within a case should be able
    # to reuse the output, object directory or previously observed headers.
    modules = sorted(p.stem for p in root.glob("macos_*.py")) if group == "macos" else ["separate_" + group]
    count = 0
    for module in modules:
        for name, case in vars(import_module(module)).items():
            if name.startswith("test_"):
                with TemporaryDirectory(dir=root) as tmp:
                    case(compiler, Path(tmp))
                count += 1
    assert count, f"no cases found for {group}"
    print(f"{group}  {count} passed", flush=True)


if __name__ == "__main__":
    if len(sys.argv) < 2 or set(sys.argv[2:]) - set(groups):
        sys.exit(f"usage: {sys.argv[0]} path/to/ftlc [{'|'.join(groups)} ...]")
    for group in sys.argv[2:] or groups:
        run(Path(sys.argv[1]).resolve(), group)
