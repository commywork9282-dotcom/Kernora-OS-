#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import subprocess
import sys
import tempfile
import time

WIDTH, HEIGHT = 1280, 800
LEFT, TOP = 160, 80


def picture_after(engine, demo, runtime, seconds):
    path = os.path.join(runtime, f"after-{seconds}.pam")
    done = subprocess.run(
        [engine, "--headless", f"{WIDTH}x{HEIGHT}", "--picture", path, "--",
         "sh", "-c", f'"$0" --seconds 20 & sleep {seconds}', demo],
        capture_output=True, text=True, timeout=15)
    assert done.returncode == 0, done.stderr
    with open(path, "rb") as stream:
        header, pixels = stream.read().split(b"ENDHDR\n", 1)
    assert f"WIDTH {WIDTH}\nHEIGHT {HEIGHT}\n".encode() in header, header
    assert len(pixels) == WIDTH * HEIGHT * 4

    def pixel(x, y):
        start = ((TOP + y) * WIDTH + LEFT + x) * 4
        return tuple(pixels[start:start + 3])
    return pixel


def near(one, other, allowed=6):
    return all(abs(a - b) <= allowed for a, b in zip(one, other))


def run(engine, demo, runtime):
    red = (242, 107, 102)
    early = picture_after(engine, demo, runtime, 1)
    assert early(-40, 100) == (0, 0, 0), "something is drawn beside the window"
    assert early(0, 0) == (0, 0, 0) and early(959, 639) == (0, 0, 0), "the window has square corners"
    assert sum(early(480, 320)) > 60, "the picture is missing"
    assert near(early(24 + 48 + 28, 24 + 72 + 28), red), "the card is not in the first corner"
    late = picture_after(engine, demo, runtime, 4)
    assert near(late(960 - 24 - 320 + 48 + 28, 24 + 72 + 28), red), "the card did not move by itself"
    assert not near(late(24 + 48 + 28, 24 + 72 + 28), red), "the card is still in the first corner"


def ends_by_itself(engine, demo):
    done = subprocess.run([engine, "--headless", "640x480", "--", demo, "--seconds", "1"], capture_output=True, text=True, timeout=5)
    assert done.returncode == 0, done.stderr


def no_server(demo):
    done = subprocess.run([demo, "--seconds", "2"], capture_output=True, text=True, timeout=2)
    assert done.returncode == 1 and "no display engine" in done.stderr, done.stderr


def killed(engine, demo, runtime):
    server = subprocess.Popen([engine, "--headless", "640x480"], stderr=subprocess.DEVNULL)
    try:
        until = time.monotonic() + 5
        while not os.path.exists(os.path.join(runtime, "kdp-0")):
            assert time.monotonic() < until, "the engine did not start"
            time.sleep(0.02)
        client = subprocess.Popen([demo, "--seconds", "20"], stderr=subprocess.PIPE, text=True)
        time.sleep(1)
        assert client.poll() is None, "the demo ended too early"
        server.kill()
        message = client.communicate(timeout=2)[1]
        assert client.returncode == 1 and "connection is lost" in message, message
    finally:
        server.kill()
        server.wait()


with tempfile.TemporaryDirectory(prefix="kdp-demo-") as directory:
    os.environ["XDG_RUNTIME_DIR"] = directory
    mode, *programs = sys.argv[1:]
    if mode == "run":
        run(*programs, directory)
        ends_by_itself(*programs)
    elif mode == "no-server":
        no_server(*programs)
    else:
        killed(*programs, directory)
