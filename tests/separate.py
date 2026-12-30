"""Run the compiler and linker regressions on macOS and Linux."""
import argparse
from importlib import import_module
from multiprocessing import Pool
import os
from pathlib import Path
import shutil
import signal
import sys
from tempfile import TemporaryDirectory
from time import monotonic
import traceback

root = Path(__file__).resolve().parent
time_limit = 60  # seconds for one case, far more than any needs


def discover():
    tests = {}
    for path in sorted(root.glob("*/*.py")):
        group = path.parent.name
        if group in ("macos", "linux") and (group == "macos") != (sys.platform == "darwin"):
            continue
        module = import_module(f"{group}.{path.stem}")
        if not getattr(module, "enabled", True):
            continue
        for key, case in vars(module).items():
            if key.startswith("test_") and case is not None:
                name = f"{group}.{key[5:]}"
                assert name not in tests, f"duplicate test {name}"
                tests[name] = case
    return tests


def expired(*_):
    raise TimeoutError(f"still running after {time_limit} s")


def run(task):
    compiler, name, case = task
    try:
        # Keep each edit sequence in one directory and process. A worker can
        # run another case later, so always replace the inherited cache path.
        with TemporaryDirectory() as tmp:
            work = Path(tmp).resolve()
            os.environ["FTLC_CACHE_DIR"] = str(work / "cache")
            fixture = root.joinpath(*name.split("."))
            if fixture.is_dir():
                shutil.copytree(fixture, work, dirs_exist_ok=True)
            # A stuck compiler must fail its own case, not stall the run.
            signal.signal(signal.SIGALRM, expired)
            signal.alarm(time_limit)
            try:
                case(compiler, work)
            finally:
                signal.alarm(0)
    except Exception:
        return f"FAILED {name}\n{traceback.format_exc()}"


def main():
    start = monotonic()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler")
    parser.add_argument("selectors", metavar="group[.case]", nargs="*")
    # Most of the time on macOS is spent waiting for newly linked programs
    # to start. Overlap those waits, but bound the number of active compilers.
    parser.add_argument("-j", dest="jobs", type=int, default=min(18, 2 * (os.cpu_count() or 1)),
                        help="parallel cases (default %(default)s)")
    parser.add_argument("--reuse", metavar="DIR", help="remember which programs passed and do not start "
                        "the same bytes with the same inputs again")
    args = parser.parse_intermixed_args()
    if not __debug__:
        parser.error("these tests require Python assertions, run without -O")
    if args.jobs < 1:
        parser.error("-j must be positive")
    compiler = shutil.which(args.compiler)
    if not compiler:
        parser.error(f"compiler not found or not executable: {args.compiler}")
    compiler = Path(compiler).resolve()
    for key in ("FTLC_CACHE", "FTLC_NOCACHE", "FTLC_CACHE_SIZE", "FTLC_CACHE_VERIFY"):
        os.environ.pop(key, None)

    os.environ.pop("PASSED_PROGRAMS", None)
    if args.reuse:
        os.makedirs(args.reuse, exist_ok=True)
        os.environ["PASSED_PROGRAMS"] = os.path.abspath(args.reuse)

    tests = discover()
    selected = {}
    for selector in args.selectors:
        matches = {k: v for k, v in tests.items() if k == selector or k.startswith(selector + ".")}
        if not matches:
            group = selector.partition(".")[0]
            choices = [k for k in tests if k.startswith(group + ".")] or sorted({k.split(".")[0] for k in tests})
            parser.error(f"unknown selector {selector!r}, choose from {', '.join(choices)}")
        selected.update(matches)
    tasks = [(compiler, name, case) for name, case in (selected or tests).items()]
    if not tasks:
        parser.error("no tests found")

    jobs = min(args.jobs, len(tasks))
    if jobs == 1:
        results = list(map(run, tasks))
    else:
        # Start edit sequences and toolchain checks first. Short programs
        # fill the gaps as workers finish, without a barrier between groups.
        tasks.sort(key=lambda task: getattr(task[2], "priority", 0))
        with Pool(jobs) as pool:
            results = pool.map(run, tasks, chunksize=1)
    failures = [error for error in results if error]
    for error in failures:
        print(error, file=sys.stderr)
    print(f"{len(tasks) - len(failures)} passed, {len(failures)} failed in {monotonic() - start:.2f}s (-j{jobs})")
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
