#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

WIDTH, HEIGHT = 640, 480
RED, ORANGE, BLUE, GREEN = (255, 0, 0), (200, 100, 0), (0, 0, 255), (0, 255, 0)


def script(folder, name, text):
    path = os.path.join(folder, name)
    with open(path, "w") as stream:
        stream.write("#!/bin/sh\n" + text)
    os.chmod(path, 0o755)
    return path


def run(engine, *rest, runtime=None, whole=False):
    environment = {**os.environ, **({"XDG_RUNTIME_DIR": runtime} if runtime else {})}
    try:
        done = subprocess.run([*(["dbus-run-session", "--"] if not whole else []), engine, *([] if whole else ["--headless", f"{WIDTH}x{HEIGHT}"]), *rest], capture_output=True, text=True, timeout=18, env=environment)
    except subprocess.TimeoutExpired as late:
        raise AssertionError(f"the session does not end: {(late.stderr or b'').decode()}") from None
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


def check_bar(pixel, told):
    green = [(x, y) for y in range(HEIGHT) for x in range(WIDTH) if pixel(x, y) == GREEN]
    if not green:
        seen = {}
        for y in range(HEIGHT):
            for x in range(WIDTH):
                seen.setdefault(pixel(x, y), []).append((x, y))
        places = "".join("%s: %d pixels from %s to %s\n" % (colour, len(at), at[0], at[-1]) for colour, at in seen.items())
        raise AssertionError("the window is missing\n" + places + told)
    left, top = min(green)[0], min(y for _, y in green)
    right, bottom = max(green)[0], max(y for _, y in green)
    assert (right - left + 1, bottom - top + 1) == (400, 200), (left, top, right, bottom)
    middle = top - 20
    assert pixel(left + 2, middle) == RED, "the left end of the bar: %s\n%s" % (pixel(left + 2, middle), told)
    for x in (left + 12, left + 100, left + 200, left + 300, right - 31):
        assert pixel(x, middle) == ORANGE, "the middle of the bar at %d: %s" % (x - left, pixel(x, middle))
    assert pixel(right - 28, middle) == BLUE and pixel(right - 1, middle) == BLUE, "the button of the bar"
    assert pixel(left + 200, top - 40) == ORANGE and pixel(left + 200, top - 42) == (0, 0, 0), "the height of the bar"


def shown(folder, engine, bridge, desk, window, doing):
    path = os.path.join(folder, "picture.pam")
    told = run(engine, "--picture", path, "--", "sh", "-c", f'"$0" --desk "$1" -- "$2" 20000 & {doing}', bridge, desk, window, runtime=folder)
    check_bar(read(path), f"{doing}\n{told}")
    return told


def bar(folder, engine, bridge, desk, window, *_):
    shown(folder, engine, bridge, desk, window, "sleep 2")


def raw(path):
    with open(path, "rb") as stream:
        width, height, kind = (int(word) for word in stream.readline().split())
        pixels = stream.read()
    assert kind == 6 and len(pixels) == width * height * 4, (width, height, kind, len(pixels))

    def pixel(x, y):
        blue, green, red, _ = pixels[(y * width + x) * 4:(y * width + x) * 4 + 4]
        return red, green, blue
    return width, height, pixel


def picture(folder, engine, bridge, desk, window, shooter, _):
    screen, front = os.path.join(folder, "screen.pam"), os.path.join(folder, "front")
    allowed = "KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1"
    path = os.path.join(folder, "picture.pam")
    told = run("dbus-run-session", "--", engine, "--headless", f"{WIDTH}x{HEIGHT}", "--picture", path, "--", "sh", "-c",
               f'{allowed} "$0" --desk "$1" -- "$2" 20000 & sleep 2; "$3" CaptureWorkspace "{screen}" && "$3" CaptureActiveWindow "{front}"',
               bridge, desk, window, shooter, whole=True)
    shown_now = read(path)
    width, height, pixel = raw(screen)
    assert (width, height) == (WIDTH, HEIGHT), told
    wrong = [(x, y) for y in range(0, HEIGHT, 7) for x in range(0, WIDTH, 5) if pixel(x, y) != shown_now(x, y)]
    assert all(abs(x - WIDTH / 2) < 30 and abs(y - HEIGHT / 2) < 30 for x, y in wrong), wrong[:10]
    width, height, pixel = raw(front)
    assert (width, height) == (400, 240), (width, height)
    assert pixel(2, 20) == RED and pixel(200, 39) == ORANGE and pixel(398, 2) == BLUE and pixel(0, 40) == GREEN and pixel(399, 239) == GREEN


def corners(folder, engine, bridge, desk, window, shooter, _):
    front = os.path.join(folder, "front")
    run("dbus-run-session", "--", engine, "--headless", f"{WIDTH}x{HEIGHT}", "--", "sh", "-c",
        f'KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1 "$0" --desk "$1" -- "$2" 20000 & sleep 2; "$3" CaptureActiveWindow "{front}"',
        bridge, desk, window, shooter, whole=True)
    width, height, pixel = raw(front)
    assert (width, height) == (400, 240), (width, height)

    def lined(colour):
        return tuple(round(part + (255 - part) * 40 / 255) for part in colour)

    def near(got, wanted):
        return all(abs(a - b) <= 1 for a, b in zip(got, wanted))
    for x, y in ((0, 0), (399, 0), (0, 239), (399, 239), (3, 1), (396, 238)):
        assert pixel(x, y) == (0, 0, 0), (x, y, pixel(x, y))
    for x, y, colour in ((0, 20, RED), (200, 0, ORANGE), (399, 20, BLUE), (0, 100, GREEN), (399, 200, GREEN), (200, 239, GREEN)):
        assert near(pixel(x, y), lined(colour)), (x, y, pixel(x, y), lined(colour))
    for x, y, colour in ((2, 20, RED), (200, 2, ORANGE), (397, 20, BLUE), (2, 100, GREEN), (200, 237, GREEN), (5, 5, RED)):
        assert pixel(x, y) == colour, (x, y, pixel(x, y))


def stranger(folder, engine, bridge, desk, window, shooter, _):
    told = run("dbus-run-session", "--", engine, "--headless", f"{WIDTH}x{HEIGHT}", "--", "sh", "-c",
               '"$0" --desk "$1" -- "$2" 20000 & sleep 2; ! "$3" CaptureWorkspace "$4"',
               bridge, desk, window, shooter, os.path.join(folder, "secret"), whole=True)
    assert "NoAuthorized" in told, told
    assert not os.path.exists(os.path.join(folder, "secret"))


def dressed(shooter, screen):
    last = "there was no picture"
    end = time.monotonic() + 15
    while time.monotonic() < end:
        if subprocess.run([shooter, "CaptureWorkspace", screen], capture_output=True).returncode == 0:
            try:
                check_bar(raw(screen)[2], "")
                front = subprocess.run([shooter, "CaptureActiveWindow", screen], capture_output=True, text=True)
                assert front.returncode == 0, "there is no active window: " + front.stderr
                *size, pixel = raw(screen)
                assert size == [400, 240], size
                ends = pixel(2, 20), pixel(200, 39), pixel(398, 2), pixel(200, 200)
                assert ends == (RED, ORANGE, BLUE, GREEN), f"the picture of the window has {ends}"
                return
            except AssertionError as error:
                last = error
        time.sleep(0.05)
    sys.exit(f"the bar did not come back: {last}")


def crash_after(folder, engine, bridge, desk, window, shooter, seconds):
    own = os.path.join(folder, f"after-{seconds}")
    os.mkdir(own)
    number = os.path.join(own, "number")
    marked = script(own, "marked", f'[ -e "{number}" ] || echo $$ > "{number}"\nexport KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1\nexec "{desk}"\n')
    told = run(engine, "--", "sh", "-c", f'"$0" --desk "$1" -- "$2" 20000 & until [ -s "{number}" ]; do sleep 0.01; done; sleep {seconds}; kill -9 $(cat "{number}"); '
               '"$3" "$4" dressed "$5" "$6"', bridge, marked, window, sys.executable, os.path.abspath(__file__), shooter, os.path.join(own, "screen"), runtime=own)
    assert "starts again" in told, told


def crash(*programs):
    with ThreadPoolExecutor() as pool:
        list(pool.map(lambda seconds: crash_after(*programs[:-1], seconds), (0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 1)))


def order(folder, engine, bridge, *_):
    notes = os.path.join(folder, "notes")
    os.environ.update(DISPLAY=":987", XAUTHORITY="/unused-auth")
    slow = script(folder, "slow", f'[ -n "$KDP_SOCKET" ] && [ -n "$WAYLAND_DISPLAY" ] || exit 1\n'
                  f'[ -z "${{DISPLAY+x}}${{XAUTHORITY+x}}" ] || exit 1\n'
                  f'sleep 0.5\necho desk >> "{notes}"\neval "echo 1 >&$KDP_READY"\nexec sleep 30\n')
    program = script(folder, "program", 'test "${DISPLAY#:}" != "$DISPLAY" && test "$DISPLAY" != :987 || exit 1\n'
                     'test -f "$XAUTHORITY" && test "$(stat -c %a "$XAUTHORITY")" = 600 || exit 1\n'
                     f'echo "program ${{KDP_SOCKET:-}}${{KDP_READY:-}}" >> "{notes}"\n')
    run(engine, "--", bridge, "--desk", slow, "--", program)
    with open(notes) as stream:
        assert stream.read().split("\n") == ["desk", "program ", ""]
    os.unlink(notes)
    told = run(engine, "--", bridge, "--desk", "/nowhere/desk", "--", program)
    with open(notes) as stream:
        assert stream.read() == "program \n", told


if sys.argv[1] == "dressed":
    dressed(*sys.argv[2:])
    sys.exit()

with tempfile.TemporaryDirectory(prefix="kdp-desk-") as directory:
    case, *programs = sys.argv[1:]
    config = os.path.join(directory, "config")
    os.mkdir(config)
    with open(os.path.join(config, "kwinrc"), "w") as stream:
        stream.write("[org.kde.kdecoration2]\nlibrary=test-bar\n[KDE]\nAnimationDurationFactor=0\n")
        if case != "corners":
            stream.write("[Plugins]\nkwin4_effect_shapecornersEnabled=false\n")
    os.environ.update(XDG_RUNTIME_DIR=directory, XDG_CONFIG_HOME=config, HOME=directory, QT_PLUGIN_PATH=programs[-1], QT_QPA_PLATFORM="wayland")
    {"bar": bar, "crash": crash, "order": order, "picture": picture, "corners": corners, "stranger": stranger}[case](directory, *programs)
