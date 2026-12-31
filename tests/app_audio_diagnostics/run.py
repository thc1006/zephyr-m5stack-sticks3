#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build audio.c with fake Zephyr APIs and make their calls fail.

CC selects the compiler and CFLAGS can add sanitizers. The I2S DMA and the
Zephyr scheduler are not part of this test.
"""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
HEADERS = (
    "kernel.h", "device.h", "audio/codec.h", "drivers/gpio.h",
    "drivers/i2c.h", "drivers/i2s.h", "logging/log.h",
)


def main():
    compiler = shlex.split(os.environ.get("CC", "cc"))
    if shutil.which(compiler[0]) is None:
        message = f"tests/app_audio_diagnostics: no C compiler ({compiler[0]})"
        if os.environ.get("CI"):
            sys.exit(message)
        print(f"SKIPPED {message}")
        return
    with tempfile.TemporaryDirectory(prefix="audio-diagnostics-") as directory:
        build = Path(directory)
        # The declarations are in host_api.h. These headers only satisfy the
        # includes in the audio sources.
        for name in HEADERS:
            header = build / "zephyr" / name
            header.parent.mkdir(parents=True, exist_ok=True)
            header.write_text("/* See host_api.h. */\n", encoding="utf-8")
        output = build / "test"
        command = compiler + [
            "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
            "-O2", "-g", "-I", str(build), "-I", str(HERE),
            *shlex.split(os.environ.get("CFLAGS", "")),
            str(HERE / "main.c"), str(ROOT / "app/src/audio_dsp.c"),
            "-o", str(output),
        ]
        subprocess.run(command, check=True)
        subprocess.run([str(output)], check=True, timeout=30)


if __name__ == "__main__":
    main()
