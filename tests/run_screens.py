#!/usr/bin/env python3
"""Run every desktop-runner screen trace and compare its printed drawing output."""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def prepare(screens, card, env):
    """An app's folder with the files it ships (files), its own test card (screens/card), web (screens/net)
    or a program that answers for the web (screens/server.py), clock (screens/time.txt, Unix time)
    and what is typed on the keyboard (screens/typed.txt).

    Apps with CrossRetro's own screens (a ui/ folder) are played with buttons only:
    their moving frame is drawn only on a reader without touch.
    """
    if (screens.parent / "ui").is_dir():
        env["DECK_TOUCH"] = "0"
    if (screens.parent / "files").is_dir():
        shutil.copytree(screens.parent / "files", Path(card) / "app", dirs_exist_ok=True)
    if (screens / "card").is_dir():
        shutil.copytree(screens / "card", card, dirs_exist_ok=True)
    if (screens / "net").is_dir():
        env["DECK_NET_ROOT"] = str((screens / "net").resolve())
    if (screens / "server.py").is_file():
        env["DECK_NET_RUN"] = f'"{sys.executable}" {(screens / "server.py").resolve()}'
    if (screens / "time.txt").is_file():
        env["DECK_TIME"] = (screens / "time.txt").read_text(encoding="utf-8").strip()
    if (screens / "typed.txt").is_file():
        env["DECK_TEXT"] = (screens / "typed.txt").read_text(encoding="utf-8").strip()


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
        screens = root / "apps" / app / "screens"
        traces = sorted(screens.glob("*.in")) if screens.exists() else []
        if not traces:
            print(f"{app}: missing screen trace in {screens}")
            failed += 1
            continue
        binary = Path(args.build) / app / "app.bin"
        if not binary.exists():
            print(f"{app}: missing {binary}")
            failed += 1
            continue
        for in_path in traces:
            out_path = in_path.with_suffix(".out")
            if not out_path.exists():
                print(f"{app}: missing expected output {out_path}")
                failed += 1
                continue
            env = dict(os.environ)
            env["DECK_SCREEN"] = "480x800"
            env["DECK_RANDOM_SEED"] = "12648430"
            # What an X4 has for an app, unless the app says it needs more (tools/check_memory.py).
            if "psram" not in (root / "apps" / app / "manifest.json").read_text(encoding="utf-8"):
                env["DECK_MEM_CAP"] = "90112"
            # A fresh card per trace: saved files never leak between runs or onto the real disk.
            with tempfile.TemporaryDirectory() as card:
                env["DECK_FS_ROOT"] = card
                prepare(screens, card, env)
                result = subprocess.run([str(runner), str(binary)], input=in_path.read_text(encoding="utf-8"),
                                        capture_output=True, encoding="utf-8", env=env)
            actual = result.stdout.replace("\r\n", "\n")
            expected = out_path.read_text(encoding="utf-8").replace("\r\n", "\n")
            ran += 1
            label = f"{app}/{in_path.stem}"
            if result.returncode != 0:
                failed += 1
                print(f"{label}: runner exited with {result.returncode}")
                continue
            if actual != expected:
                failed += 1
                print(f"{label}: screen output differs")
                for i, (a, e) in enumerate(zip(actual.splitlines(), expected.splitlines())):
                    if a != e:
                        print(f"  line {i + 1}: got  {a!r}\n  line {i + 1}: want {e!r}")
                        break
                if len(actual.splitlines()) != len(expected.splitlines()):
                    print(f"  line counts: got {len(actual.splitlines())}, want {len(expected.splitlines())}")
                continue
            if "fault" in actual or "load error" in actual or "panic" in actual:
                failed += 1
                print(f"{label}: fault, panic or load error")
    if failed:
        print(f"screen tests: {failed} failed of {ran}")
        return 1
    print(f"screen tests: {ran} passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
