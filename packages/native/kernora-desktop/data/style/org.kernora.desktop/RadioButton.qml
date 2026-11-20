/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.desktop as Desktop
import "impl"

Desktop.RadioButton {
    id: control

    spacing: 10

    indicator: MRadio {
        x: control.text.length > 0
            ? (control.mirrored ? control.width - width - control.rightPadding : control.leftPadding)
            : control.leftPadding + (control.availableWidth - width) / 2
        y: control.topPadding + Math.round((control.availableHeight - height) / 2)
        checked: control.checked
        hovered: control.hovered
        pressed: control.pressed
        focused: control.visualFocus
        opacity: control.enabled ? 1 : 0.38

        function pixelMetric(name: string): int {
            return name.indexOf("indicatorwidth") >= 0 ? width : control.spacing;
        }
    }
}
