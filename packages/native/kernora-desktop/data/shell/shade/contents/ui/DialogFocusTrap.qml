/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window

Item {
    id: trap

    property Item scope: null
    readonly property bool active: scope !== null && inside(Window.activeFocusItem)

    function inside(item: Item): bool {
        for (let at = item; at; at = at.parent) {
            if (at === scope) {
                return true;
            }
        }
        return false;
    }

    function move(forward: bool): void {
        const start = Window.activeFocusItem;
        const from = start && start.activeFocusOnTab && inside(start) ? start : scope;
        let next = from.nextItemInFocusChain(forward);
        for (let step = 0; next && next !== from && step < 512; ++step) {
            if (inside(next)) {
                next.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason);
                return;
            }
            next = next.nextItemInFocusChain(forward);
        }
    }

    Shortcut {
        sequences: ["Tab"]
        enabled: trap.active
        onActivated: trap.move(true)
    }
    Shortcut {
        sequences: ["Shift+Tab"]
        enabled: trap.active
        onActivated: trap.move(false)
    }
}
