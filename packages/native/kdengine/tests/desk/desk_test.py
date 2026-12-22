#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import subprocess
import sys
import tempfile

WIDTH, HEIGHT = 640, 480
RED, ORANGE, BLUE, GREEN = (255, 0, 0), (200, 100, 0), (0, 0, 255), (0, 255, 0)


def script(folder, name, text):
    path = os.path.join(folder, name)
    with open(path, "w") as stream:
        stream.write("#!/bin/sh\n" + text)
    os.chmod(path, 0o755)
    return path


def run(engine, *rest):
    done = subprocess.run([engine, "--headless", f"{WIDTH}x{HEIGHT}", *rest], capture_output=True, text=True, timeout=18)
    assert done.returncode == 0, done.stderr
    return done.stderr


def read(path):
    with open(path, "rb") as stream:
        header, pixels = stream.read().split(b"ENDHDR\n", 1)
    assert f"WIDTH {WIDTH}\nHEIGHT {HEIGHT}\n".encode() in header, header

    def pixel(x, y):
        start = (y * WIDTH + x) * 4
        return tuple(pixels[start:start + 3])
    return pixel


def check_bar(path, told):
    pixel = read(path)
    green = [(x, y) for y in range(HEIGHT) for x in range(WIDTH) if pixel(x, y) == GREEN]
    assert green, "the window is missing\n" + told
    left, top = min(green)[0], min(y for _, y in green)
    right, bottom = max(green)[0], max(y for _, y in green)
    assert (right - left + 1, bottom - top + 1) == (400, 200), (left, top, right, bottom)
    middle = top - 20
    assert pixel(left + 2, middle) == RED, "the left end of the bar: %s\n%s" % (pixel(left + 2, middle), told)
    for x in (left + 12, left + 100, left + 200, left + 300, right - 31):
        assert pixel(x, middle) == ORANGE, "the middle of the bar at %d: %s" % (x - left, pixel(x, middle))
    assert pixel(right - 28, middle) == BLUE and pixel(right - 1, middle) == BLUE, "the button of the bar"
    assert pixel(left + 200, top - 40) == ORANGE and pixel(left + 200, top - 42) == (0, 0, 0), "the height of the bar"


def shown(folder, engine, bridge, desk, window, seconds):
    path = os.path.join(folder, "picture.pam")
    told = run(engine, "--picture", path, "--", bridge, "--desk", desk, "--", "sh", "-c", f'"$0" 20000 & sleep {seconds}', window)
    check_bar(path, told)
    return told


def bar(folder, engine, bridge, desk, window, _):
    shown(folder, engine, bridge, desk, window, 1.5)


def crash(folder, engine, bridge, desk, window, _):
    first = os.path.join(folder, "first")
    falling = script(folder, "falling", f'[ -e "{first}" ] && exec "{desk}"\n: > "{first}"\n"{desk}" &\nsleep 1\nkill -9 $!\nkill -9 $$\n')
    told = shown(folder, engine, bridge, falling, window, 3)
    assert "starts again" in told, told


def order(folder, engine, bridge, *_):
    notes = os.path.join(folder, "notes")
    slow = script(folder, "slow", f'[ -n "$KDP_SOCKET" ] && [ -n "$WAYLAND_DISPLAY" ] || exit 1\nsleep 0.5\necho desk >> "{notes}"\neval "echo 1 >&$KDP_READY"\nexec sleep 30\n')
    program = script(folder, "program", f'echo "program ${{KDP_SOCKET:-}}${{KDP_READY:-}}" >> "{notes}"\n')
    run(engine, "--", bridge, "--desk", slow, "--", program)
    with open(notes) as stream:
        assert stream.read().split("\n") == ["desk", "program ", ""]
    os.unlink(notes)
    told = run(engine, "--", bridge, "--desk", "/nowhere/desk", "--", program)
    with open(notes) as stream:
        assert stream.read() == "program \n", told


with tempfile.TemporaryDirectory(prefix="kdp-desk-") as directory:
    case, *programs = sys.argv[1:]
    config = os.path.join(directory, "config")
    os.mkdir(config)
    with open(os.path.join(config, "kwinrc"), "w") as stream:
        stream.write("[org.kde.kdecoration2]\nlibrary=test-bar\n")
    os.environ.update(XDG_RUNTIME_DIR=directory, XDG_CONFIG_HOME=config, HOME=directory, QT_PLUGIN_PATH=programs[-1], QT_QPA_PLATFORM="wayland")
    {"bar": bar, "crash": crash, "order": order}[case](directory, *programs)
