#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build an app source file with fake Zephyr APIs and run its test."""

import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture")
    parser.add_argument("--source-root", type=Path)
    parser.add_argument("--case", default="all")
    args = parser.parse_args()
    compiler = shlex.split(os.environ.get("CC", "cc"))
    if shutil.which(compiler[0]) is None:
        message = f"tests/host {args.fixture}: no C compiler ({compiler[0]})"
        if os.environ.get("CI"):
            sys.exit(message)
        print(f"SKIPPED {message}")
        return
    test_root = Path(__file__).resolve().parent
    root = (args.source_root or test_root.parent.parent).resolve()
    fixture = test_root / args.fixture
    config = json.loads((fixture / "config.json").read_text())
    with tempfile.TemporaryDirectory(prefix="sticks3-host-") as name:
        temp = Path(name)
        for header in config["headers"]:
            path = temp / header
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text('#include "fakes.h"\n')
        command = compiler + ["-std=c11", "-Wall", "-Wextra", "-Werror",
                              "-Wno-unused-parameter", "-Wno-unused-function",
                              "-Wno-unused-variable", "-pthread"]
        command += shlex.split(os.environ.get("CFLAGS", "-O2"))
        command += ["-I", str(temp), "-I", str(fixture), "-I", str(root)]
        command += [str(fixture / "test.c")]
        command += [str(root / source) for source in config.get("sources", [])]
        command += ["-o", str(temp / "test")]
        subprocess.run(command, check=True)
        cases = config.get("cases", ["all"]) if args.case == "all" else [args.case]
        for case in cases:
            subprocess.run([str(temp / "test"), case], check=True, timeout=60)


if __name__ == "__main__":
    main()
