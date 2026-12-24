#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
"""engine_returns.py CASE KENGINE KDP-SUPERVISE KDP-BRIDGE : what is left when the display engine ends"""
import os
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time

case, *programs = sys.argv[1:]
engine, supervise, bridge = map(os.path.abspath, programs)


def until(what, wanted, seconds=20):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if found := wanted():
            return found
        time.sleep(0.01)
    sys.exit(f"{what} did not happen")


class Session:
    def __init__(self, directory, engine_script=None, patience=30):
        self.directory = directory
        self.path = os.path.join(directory, "wayland-0")
        self.pids = os.path.join(directory, "engines")
        self.words = os.path.join(directory, "words")
        self.starts = os.path.join(directory, "announcers")
        run = engine_script or f'exec "{engine}" --headless 320x240 "$@"'
        self.script("engine", f'echo $$ >> "{self.pids}"\n{run}\n')
        self.script("announcer", f'echo "$KDP_DISPLAY" >> "{self.starts}"\nexec cat >> "{self.words}"\n')
        environment = {**os.environ, "XDG_RUNTIME_DIR": directory, "HOME": directory, "XDG_CONFIG_HOME": directory}
        for name in ("WAYLAND_DISPLAY", "DISPLAY", "KDP_SOCKET", "KDP_DISPLAY"):
            environment.pop(name, None)
        self.log = open(os.path.join(directory, "log"), "w+")
        self.process = subprocess.Popen([supervise, "--patience", str(patience), "--engine", os.path.join(directory, "engine"), "--announce", os.path.join(directory, "announcer"), bridge],
                                        env=environment, stdout=self.log, stderr=subprocess.STDOUT)

    def script(self, name, text):
        path = os.path.join(self.directory, name)
        with open(path, "w") as file:
            file.write("#!/bin/sh\n" + text)
        os.chmod(path, 0o755)

    def lines(self, path):
        try:
            with open(path) as file:
                return file.read().splitlines()
        except FileNotFoundError:
            return []

    def engine(self, number):
        return int(until(f"start {number} of the engine", lambda: len(self.lines(self.pids)) >= number and self.lines(self.pids)[number - 1]))

    def announced(self, times):
        until(f"announcement {times}", lambda: self.lines(self.words).count("WAYLAND_DISPLAY=wayland-0") == times)

    def ended(self, seconds=20):
        return until("the end of the session", lambda: self.process.poll() is not None and [self.process.returncode], seconds)[0]

    def failed(self):
        return os.path.exists(os.path.join(self.directory, "kdp-failed"))

    def closed(self):
        assert not os.path.exists(self.path) and not os.path.exists(self.path + ".lock"), "the Wayland socket is still there"


class Guest:
    def __init__(self, path):
        self.socket = socket.socket(socket.AF_UNIX)
        self.socket.settimeout(20)
        self.socket.connect(path)

    def greeted(self):
        self.socket.sendall(struct.pack("=III", 1, 12 << 16, 2))
        return len(self.socket.recv(12)) == 12

    def left(self):
        told = b""
        try:
            while more := self.socket.recv(4096):
                told += more
        except ConnectionResetError:
            pass
        assert b"display engine" not in told, "an error makes the program end instead of connecting again"
        return True


def returns(directory):
    session = Session(directory)
    session.announced(1)
    first = Guest(session.path)
    assert first.greeted()
    os.kill(session.engine(1), signal.SIGSEGV)
    assert first.left(), "the program was not let go"
    second = Guest(session.path)
    assert second.greeted(), "nobody answered after the crash"
    session.announced(2)
    assert session.engine(2) != session.engine(1)
    os.kill(session.engine(2), signal.SIGKILL)
    assert second.left()
    third = Guest(session.path)
    assert third.greeted()
    session.announced(3)
    assert session.lines(session.starts) == ["kdp-0"], session.lines(session.starts)
    session.process.send_signal(signal.SIGTERM)
    assert session.ended() == 0 and not session.failed()
    session.closed()
    assert third.left()
    until("the end of the engine", lambda: not os.path.exists(f"/proc/{session.engine(3)}"))


def gives_up(directory):
    session = Session(directory)
    for number in range(1, 5):
        session.announced(number)
        os.kill(session.engine(number), signal.SIGSEGV)
    assert session.ended() == 69 and session.failed()
    assert len(session.lines(session.pids)) == 4
    session.closed()


def cannot_start(directory):
    session = Session(directory, "exit 69")
    assert session.ended() == 69 and session.failed()
    assert len(session.lines(session.pids)) == 1 and not session.lines(session.starts)
    session.closed()


def never_ready(directory):
    session = Session(directory, "exec sleep 600", patience=2)
    started = time.monotonic()
    assert session.ended(12) == 69 and session.failed()
    assert time.monotonic() - started > 1.5, "the engine had no time to get ready"
    assert len(session.lines(session.pids)) == 1 and not os.path.exists(f"/proc/{session.engine(1)}")


def pipe_kept(directory):
    session = Session(directory, f'sleep 30 > /dev/null 2>&1 &\necho $! > "{directory}/other"\nexec "{engine}" --headless 320x240 "$@"')
    try:
        until("the start", lambda: session.lines(session.words), 15)
    finally:
        os.kill(int(session.lines(os.path.join(directory, "other"))[0]), signal.SIGTERM)
    session.process.send_signal(signal.SIGTERM)
    assert session.ended() == 0


def second_start_fails(directory):
    session = Session(directory, f'[ "$(wc -l < "{directory}/engines")" = 1 ] || exit 69\nexec "{engine}" --headless 320x240 "$@"')
    session.announced(1)
    os.kill(session.engine(1), signal.SIGSEGV)
    assert session.ended() == 69 and session.failed()
    assert len(session.lines(session.pids)) == 4


def asked_to_end(directory):
    session = Session(directory)
    session.announced(1)
    os.kill(session.engine(1), signal.SIGTERM)
    assert session.ended() == 0 and not session.failed()
    session.closed()


with tempfile.TemporaryDirectory(prefix="kdp-returns-") as directory:
    os.chmod(directory, 0o700)
    try:
        globals()[case](directory)
    except (Exception, SystemExit):
        with open(os.path.join(directory, "log")) as log:
            sys.stderr.write(log.read())
        raise
