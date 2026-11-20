/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.desktop as Desktop
import "private" as P
import "impl"

Desktop.CheckDelegate {
    id: control

    indicator: MCheckBox {
        x: control.mirrored ? control.leftPadding : control.width - width - control.rightPadding
        y: control.topPadding + Math.round((control.availableHeight - height) / 2)
        checked: control.checkState === Qt.Checked
        indeterminate: control.checkState === Qt.PartiallyChecked
        hovered: control.hovered
        pressed: control.pressed
        focused: control.visualFocus
        opacity: control.enabled ? 1 : 0.38
    }

    background: P.ListItemBackground {
        anchors.fill: parent
        control: control
    }
}
