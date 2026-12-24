<!-- SPDX-FileCopyrightText: 2026 Kernora Developers -->
<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# KDP Desk

The bridge starts the shell-role desk and waits for its readiness pipe before
starting the session program. The desk initializes KGlobalAccelD and registers
the `kwin` actions before signaling readiness. KGlobalAccelD owns
`org.kde.kglobalaccel`, handles action invocation, and reads and writes
`kglobalshortcutsrc` in its normal format. The bridge restarts the desk on exit.

The desk's KGlobalAccelD platform converts Qt key combinations into XKB
symbols and sends an entire replacement table to KEngine. The engine uses the
seat's keymap and effective layout, with a Latin fallback for letter shortcuts.
It decides whether to deliver each key locally. KDP keeps the route chosen on
press until release and generates repeat events at the seat rate. Modifier-only
shortcuts are decided at release after an uninterrupted tap.

The KDP table also accepts button and wheel bindings. KGlobalAccelD 6.3.6
exposes keyboard registrations. Its pointer and axis callbacks clear the
library's modifier-only state and have no pointer or wheel registration path.

Window action handlers and the `kwin` action catalog live in
`src/desk/actions.cpp`. The `/KWin` object offers show desktop with its property
and signal, the current desktop, reconfigure, killing a window, and the two
questions about a window. While a window is chosen for killing, the message of
KWin's own `kwin/onscreennotification` stands in the middle of the free place and
fades while the pointer is over it.

`src/desk/scripting.cpp` is KWin's `/Scripting`: `start` reads the packages in
`kwin/scripts`, loads those that `kwinrc` or their metadata turn on, unloads the
others and runs what does not run yet. It is called at the start and on every
reconfigure. A JavaScript script sees `workspace`, `KWin`, `QTimer`,
`readConfig`, `callDBus`, `registerShortcut` and the assertions. `options` is an
empty object, screen edges are refused, entries for the window menu are ignored.
Windows and the workspace have KWin's properties and the real virtual desktops.
Setting `frameGeometry` without a new size counts at once, a new size when the
window has it, as with KWin.

## Small services of KWin

Each of these has the object, the names and the answers KWin 6.3.6 has, so the settings, the launcher and the session
manager do not know the difference.

| Source | Object | What it does |
| --- | --- | --- |
| `session.cpp` | `/Session` | Tells the session manager which windows may close, asks them to, and closes them at logging out |
| `picker.cpp`, `colour_picker.cpp` | `/ColorPicker` | Lets the user choose a window or a pixel |
| `screenshot.cpp` | `/org/kde/KWin/ScreenShot2` | Pictures of windows, places and screens |
| `blend.cpp` | `/org/kde/KWin/BlendChanges` | Fades the old colours of the desktop into the new ones (`desk.blend`) |
| `locator.cpp` | `/org/kde/KWin/Effect/OutputLocator1` | Shows on every screen its name and size for 2.5 s |
| `runner.cpp` | `/WindowsRunner` | Finds windows and their actions for the launcher |
| `compositing.h` | `/Compositor` | Says that there is compositing with OpenGL |
| `bell.cpp` | `/org/kde/KWin/Effect/SystemBell1` | Sound and flash of the bell, set up in `kaccessrc`, group Bell |

The bell makes at most one sound in 100 ms and one flash in 700 ms. The sound is `bell` of the sound theme in
`kdeglobals`, or the file that `kaccessrc` names.
