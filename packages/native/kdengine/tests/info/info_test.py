#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import re
import subprocess
import sys
import tempfile

LINES = [
    "protocol 1",
    "roles shell bridge capture lock",
    "screen 1: 800x560 at 0,0 scale 1.25 75.000 Hz",
    "seat: pointer keyboard",
    "repeat: 600 ms, every 40 ms",
]
DEVICE = re.compile(r"dma-buf: device \d+:\d+, (\d+) formats")
ROW = re.compile(r"  [ -~]{4} 0x[0-9a-f]{16}")


def call(program, runtime):
    return subprocess.run(program, capture_output=True, text=True, timeout=10, cwd=runtime,
                          env={**os.environ, "XDG_RUNTIME_DIR": runtime})


def run(engine, info, runtime):
    for option in [], ["--formats"]:
        done = call([engine, "--headless", "1000x700@75", "--scale", "1.25", "--", info, *option], runtime)
        assert done.returncode == 0, f"exit {done.returncode}: {done.stderr}"
        lines = done.stdout.splitlines()
        assert lines[:5] == LINES, done.stdout
        device = DEVICE.fullmatch(lines[5])
        assert device or lines[5] == "dma-buf: none", lines[5]
        rows = lines[6:]
        assert len(rows) == (int(device[1]) if device and option else 0), done.stdout
        assert all(ROW.fullmatch(row) for row in rows), done.stdout


def no_server(info, runtime):
    done = call([info], runtime)
    assert done.returncode == 1 and done.stdout == "", done
    assert len(done.stderr.splitlines()) == 1, done.stderr


def bad_option(info, runtime):
    done = call([info, "--unknown"], runtime)
    assert done.returncode == 64 and done.stdout == "", done
    assert "usage:" in done.stderr, done.stderr


mode, *programs = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="kdp-info-") as directory:
    {"run": run, "no-server": no_server, "bad-option": bad_option}[mode](*programs, directory)
