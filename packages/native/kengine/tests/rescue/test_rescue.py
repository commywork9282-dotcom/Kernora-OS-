# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import struct
import subprocess
import sys
import tempfile
import time
import unittest

PROGRAM = sys.argv.pop(1)
EV_SYN, EV_KEY, SYN_REPORT, SYN_DROPPED = 0, 1, 0, 3
LEFT = {"ctrl": 29, "alt": 56, "shift": 42}
RIGHT = {"ctrl": 97, "alt": 100, "shift": 54}
F12, F11, KEY_A = 88, 87, 30


def event(kind, code, value):
    return struct.pack("llHHi", 0, 0, kind, code, value)


class Base(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        base = self.folder.name
        self.state = os.path.join(base, "state with space")
        self.input = os.path.join(base, "input")
        self.trace = os.path.join(base, "trace")
        os.mkdir(self.state)
        os.mkdir(self.input)
        self.enable()
        self.collect = self.script("collect", f'echo "collect $* on=$(test -e "{self.state}/enabled" && echo yes || echo no)" >> "{self.trace}"')
        self.restart = self.script("restart", f'echo restart >> "{self.trace}"')
        self.keyboards = {}
        self.process = None

    def tearDown(self):
        for writer in self.keyboards.values():
            os.close(writer)
        if self.process:
            self.process.kill()
            self.process.communicate()
        os.chmod(self.state, 0o755)
        self.folder.cleanup()

    def enable(self):
        with open(os.path.join(self.state, "enabled"), "w") as file:
            file.write("1\n")

    def script(self, name, body):
        path = os.path.join(self.folder.name, name)
        with open(path, "w") as file:
            file.write("#!/bin/sh\n" + body + "\n")
        os.chmod(path, 0o755)
        return path

    def plug(self, name):
        path = os.path.join(self.input, name)
        os.mkfifo(path)
        self.keyboards[name] = os.open(path, os.O_RDWR)

    def unplug(self, name):
        os.unlink(os.path.join(self.input, name))
        os.close(self.keyboards.pop(name))

    def start(self):
        self.process = subprocess.Popen(
            [PROGRAM, "--state", self.state, "--input-dir", self.input, "--collect", self.collect, "--reboot", self.restart, "--no-realtime"],
            stderr=subprocess.PIPE, env={"PATH": os.environ["PATH"]})
        self.assertIn(b"watching", self.process.stderr.readline())

    def key(self, name, code, value):
        os.write(self.keyboards[name], event(EV_KEY, code, value) + event(EV_SYN, SYN_REPORT, 0))

    def press(self, name, *codes):
        for code in codes:
            self.key(name, code, 1)

    def lines(self):
        try:
            with open(self.trace) as file:
                return file.read().splitlines()
        except FileNotFoundError:
            return []

    def expect(self, wanted, limit=5.0):
        end = time.monotonic() + limit
        while time.monotonic() < end and self.lines() != wanted:
            time.sleep(0.02)
        self.assertEqual(self.lines(), wanted)

    def expect_nothing(self):
        time.sleep(0.4)
        self.assertEqual(self.lines(), [])
        self.assertIsNone(self.process.poll())
        self.assertTrue(os.path.exists(os.path.join(self.state, "enabled")))

    DONE = ["collect keys on=no", "restart"]


class Rescue(Base):
    def test_left_keys(self):
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12)
        self.expect(self.DONE)
        self.assertFalse(os.path.exists(os.path.join(self.state, "enabled")))
        with open(os.path.join(self.state, "last-rescue")) as file:
            self.assertRegex(file.read(), r"^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ keys\n$")

    def test_right_keys_in_another_order(self):
        self.plug("event0")
        self.start()
        self.press("event0", F12, RIGHT["shift"], RIGHT["ctrl"], RIGHT["alt"])
        self.expect(self.DONE)

    def test_keys_spread_over_two_devices(self):
        self.plug("event0")
        self.plug("event1")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["shift"])
        self.press("event1", RIGHT["alt"], F12)
        self.expect(self.DONE)

    def test_incomplete_combinations(self):
        self.plug("event0")
        self.start()
        combination = [LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12]
        for missing in combination:
            keys = [code for code in combination if code != missing]
            self.press("event0", *keys, KEY_A, F11)
            for code in keys + [KEY_A, F11]:
                self.key("event0", code, 0)
        self.expect_nothing()

    def test_released_key_does_not_count(self):
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"])
        self.key("event0", LEFT["alt"], 0)
        self.press("event0", F12)
        self.expect_nothing()

    def test_removed_device_releases_its_keys(self):
        self.plug("event0")
        self.plug("event1")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"])
        time.sleep(0.2)
        self.unplug("event0")
        time.sleep(0.2)
        self.press("event1", F12)
        self.expect_nothing()

    def test_keyboard_plugged_in_later(self):
        self.start()
        self.plug("event7")
        time.sleep(0.3)
        self.press("event7", LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12)
        self.expect(self.DONE)

    def test_dropped_events_forget_the_keys(self):
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"])
        os.write(self.keyboards["event0"], event(EV_SYN, SYN_DROPPED, 0) + event(EV_KEY, F12, 1) + event(EV_SYN, SYN_REPORT, 0))
        self.press("event0", F12)
        self.expect_nothing()

    def test_event_split_in_the_middle(self):
        self.plug("event0")
        self.start()
        data = b"".join(event(EV_KEY, code, 1) for code in (LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12))
        for at in range(0, len(data), 7):
            os.write(self.keyboards["event0"], data[at:at + 7])
            time.sleep(0.005)
        self.expect(self.DONE)

    def test_mode_is_off(self):
        os.unlink(os.path.join(self.state, "enabled"))
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12)
        time.sleep(0.4)
        self.assertEqual(self.lines(), [])
        self.assertIsNone(self.process.poll())

    def test_acts_once_while_held(self):
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12)
        self.expect(self.DONE)
        self.enable()
        for _ in range(5):
            self.key("event0", F12, 2)
        time.sleep(0.4)
        self.assertEqual(self.lines(), self.DONE)

    def test_state_that_cannot_be_changed_still_restarts(self):
        os.chmod(self.state, 0o555)
        if os.access(self.state, os.W_OK):
            self.skipTest("runs as root")
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12)
        self.expect(["collect keys on=yes", "restart"])

    def test_other_files_are_ignored(self):
        for name in ("mouse0", "js0", "event", "event" + "9" * 40):
            os.mkfifo(os.path.join(self.input, name))
        with open(os.path.join(self.input, "event3"), "w") as file:
            file.write("not a device")
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12)
        self.expect(self.DONE)

    def test_bad_arguments(self):
        for arguments in (["--what"], ["extra"], ["--state"]):
            result = subprocess.run([PROGRAM, *arguments], capture_output=True, timeout=10)
            self.assertEqual(result.returncode, 2)


class Hang(Base):
    def test_hanging_log_collection_does_not_stop_the_restart(self):
        with open(self.collect, "w") as file:
            file.write("#!/bin/sh\nsleep 600\n")
        self.plug("event0")
        self.start()
        self.press("event0", LEFT["ctrl"], LEFT["alt"], LEFT["shift"], F12)
        self.expect(["restart"], limit=22)


unittest.main()
