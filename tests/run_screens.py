#!/usr/bin/env python3
"""Run every desktop-runner screen trace and compare its printed drawing output."""

import argparse
import os
import subprocess
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--runner", required=True)
    parser.add_argument("--build", required=True)
    parser.add_argument("--apps", nargs="*", default=[])
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    runner = Path(args.runner)
    if not runner.exists() and Path(str(runner) + ".exe").exists():
        runner = Path(str(runner) + ".exe")
    if not runner.exists():
        print(f"screen tests: runner not found: {runner}")
        return 1
    failed = 0
    ran = 0
    apps = args.apps or sorted(p.name for p in (root / "apps").iterdir() if p.is_dir())
    for app in apps:
        in_path = root / "apps" / app / "screens" / f"{app}.in"
        out_path = root / "apps" / app / "screens" / f"{app}.out"
        if not in_path.exists():
            continue
        binary = Path(args.build) / app / "app.bin"
        if not binary.exists():
            print(f"{app}: missing {binary}")
            failed += 1
            continue
        env = dict(os.environ)
        env["DECK_SCREEN"] = "480x800"
        env.setdefault("DECK_RANDOM_SEED", "12648430")
        result = subprocess.run([str(runner), str(binary)], input=in_path.read_text(encoding="utf-8"),
                                capture_output=True, text=True, env=env)
        actual = result.stdout.replace("\r\n", "\n")
        expected = out_path.read_text(encoding="utf-8").replace("\r\n", "\n")
        ran += 1
        if actual != expected:
            failed += 1
            print(f"{app}: screen output differs")
            for i, (a, e) in enumerate(zip(actual.splitlines(), expected.splitlines())):
                if a != e:
                    print(f"  line {i + 1}: got  {a!r}\n  line {i + 1}: want {e!r}")
                    break
            if len(actual.splitlines()) != len(expected.splitlines()):
                print(f"  line counts: got {len(actual.splitlines())}, want {len(expected.splitlines())}")
            continue
        if "fault" in actual or "load error" in actual:
            failed += 1
            print(f"{app}: fault or load error")
    if failed:
        print(f"screen tests: {failed} failed of {ran}")
        return 1
    print(f"screen tests: {ran} passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
