#!/usr/bin/env python3
"""Builds and runs the tests of an app that has a tests folder: each
tests/test_*.cpp is a program of its own, built with the files that
tests/sources names (from the app's folder).

    python tools/run_host_tests.py --app pet --cxx "g++ <flags>"
"""

import argparse
import os
import shlex
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--app", required=True)
    parser.add_argument("--cxx", required=True, help="the compiler and its flags")
    parser.add_argument("--build", default="build")
    args = parser.parse_args()
    app = Path("apps") / args.app
    out = Path(args.build) / "tests" / f"{args.app}-tests"
    out.mkdir(parents=True, exist_ok=True)
    sources = [str(app / name) for name in (app / "tests" / "sources").read_text(encoding="utf-8").split()]
    env = dict(os.environ, TZ="UTC0")  # the apps' own clocks read local time

    def run(test):
        binary = (out / test.stem).resolve()
        built = subprocess.run([*shlex.split(args.cxx), str(test), *sources, "-o", str(binary)], capture_output=True,
                               text=True, encoding="utf-8", errors="replace")
        if built.returncode:
            return test.stem, False, built.stderr
        result = subprocess.run([str(binary)], capture_output=True, text=True, encoding="utf-8", errors="replace",
                                env=env, cwd=app / "tests")
        return test.stem, result.returncode == 0, result.stdout + result.stderr

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        results = list(pool.map(run, sorted((app / "tests").glob("test_*.cpp"))))
    for name, ok, output in results:
        if not ok:
            print(f"{args.app}/{name}: failed\n{output.strip()}")
    failed = sum(not ok for _, ok, _ in results)
    print(f"{args.app}: {len(results) - failed} of {len(results)} test programs passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
