#!/usr/bin/python3
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-2.0-or-later
import os
import re
import sys

config = os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser("~/.config")
path = os.path.join(config, "plasma-org.kde.plasma.desktop-appletsrc")
try:
    with open(path, encoding="utf-8") as handle:
        lines = handle.read().split("\n")
except OSError:
    sys.exit(0)

header = re.compile(r"^\[Containments\]\[(\d+)\]\[Applets\]\[(\d+)\]$")
plugins = {}
current = None
for line in lines:
    if line.startswith("["):
        match = header.match(line)
        current = match.groups() if match else None
    elif current and line.startswith("plugin="):
        plugins.setdefault(current[0], {})[current[1]] = line[len("plugin="):]

changed = False
section = None
for index, line in enumerate(lines):
    if line.startswith("["):
        match = re.match(r"^\[Containments\]\[(\d+)\]\[General\]$", line)
        section = match.group(1) if match else None
        continue
    if section is None or not line.startswith("AppletOrder="):
        continue
    applets = plugins.get(section, {})
    order = [item for item in line[len("AppletOrder="):].split(";") if item]
    launchers = [item for item in order if applets.get(item) == "org.kernora.launcher"]
    tasks = [item for item in order if applets.get(item) in ("org.kde.plasma.icontasks", "org.kde.plasma.taskmanager")]
    if len(launchers) != 1 or len(tasks) != 1:
        continue
    launcher, task = launchers[0], tasks[0]
    if order.index(launcher) == order.index(task) - 1:
        continue
    order.remove(launcher)
    order.insert(order.index(task), launcher)
    lines[index] = "AppletOrder=" + ";".join(order)
    changed = True

if changed:
    temporary = path + ".kernora-pixel-taskbar"
    with open(temporary, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines))
    os.replace(temporary, path)
