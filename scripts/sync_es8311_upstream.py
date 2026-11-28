#!/usr/bin/env python3
# Copyright (c) 2026 Hsiu-Chi Tsai
# SPDX-License-Identifier: Apache-2.0
"""Emit upstream driver files from this module's ES8311 sources.

Only Kconfig needs rewriting: upstream sources it inside the AUDIO_CODEC
guard, while the module needs an explicit dependency. Driver and emulator
sources and the test body are copied unchanged. The pinned Zephyr revision
uses testcase.yaml; upstream uses tests.yaml. The emulator is local to the test
application. Metadata and CMake files are not emitted by this script.

Usage: uv run scripts/sync_es8311_upstream.py <output-dir>
"""
import io
import os
import sys

# Present out of tree, absent upstream.
KCONFIG_OOT_ONLY = """	# This module sources codec options outside the subsystem guard.
	depends on AUDIO_CODEC
"""

HERE = os.path.dirname(os.path.abspath(__file__))
AUDIO = os.path.join(HERE, os.pardir, "drivers", "audio")
REPO_DRIVER = os.path.join(AUDIO, "es8311.c")
REPO_KCONFIG = os.path.join(AUDIO, "Kconfig.es8311")
TEST_SRC = os.path.join(HERE, os.pardir, "tests", "drivers", "audio", "es8311", "src")

# Files that go upstream byte-for-byte. They need no rewriting, but they DO need
# to travel with the driver: on 2026-08-09 the driver was synced with a
# rate-dependent DAC_OSR while the test upstream still asserted the old constant,
# and twister failed on a driver disagreeing with its own test. Emitting them here
# makes that a mechanical step rather than something to remember.
VERBATIM = [
    os.path.join(TEST_SRC, "emul_es8311.c"),
    os.path.join(TEST_SRC, "emul_es8311.h"),
    os.path.join(TEST_SRC, "main.c"),
]


def read(path):
    return io.open(path, encoding="utf-8", newline="\n").read()


def write(path, text):
    io.open(path, "w", encoding="utf-8", newline="\n").write(text)


def rewrite(path, src, old, new, what):
    """Replace `old` with `new`, exactly once, or fail loudly."""
    if src.count(old) != 1:
        print("error: %s must carry exactly one copy of the %s this script rewrites; "
              "found %d. If it was edited, update this script to match." %
              (path, what, src.count(old)))
        return None
    return src.replace(old, new)


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2

    outdir = argv[1]

    driver = read(REPO_DRIVER)

    kconfig = rewrite("drivers/audio/Kconfig.es8311", read(REPO_KCONFIG), KCONFIG_OOT_ONLY, "",
                      "out-of-tree `depends on AUDIO_CODEC` block")
    if kconfig is None:
        return 1

    over = [(i + 1, len(line)) for i, line in enumerate(driver.split("\n")) if len(line) > 100]
    if over:
        print("error: lines over 100 columns (upstream checkpatch limit): %s" % over)
        return 1

    write(os.path.join(outdir, "es8311.c"), driver)
    write(os.path.join(outdir, "Kconfig.es8311"), kconfig)
    names = ["es8311.c", "Kconfig.es8311"]

    for src in VERBATIM:
        if not os.path.exists(src):
            print("error: %s is missing; it must travel with the driver" % src)
            return 1
        name = os.path.basename(src)
        write(os.path.join(outdir, name), read(src))
        names.append(name)

    print("emitted -> %s: %s" % (outdir, ", ".join(names)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
