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
`src/desk/actions.cpp`. The `/KWin` object exposes show desktop, the
corresponding signal, the current desktop, and the kill-window placeholder.
