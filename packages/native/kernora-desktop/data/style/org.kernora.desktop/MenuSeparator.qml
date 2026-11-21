/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Templates as T
import "impl"

T.MenuSeparator {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: visible ? Math.max(implicitBackgroundHeight + topInset + bottomInset,
                                       implicitContentHeight + topPadding + bottomPadding) : 0

    width: parent?.width

    topPadding: M3.classic ? 4 : 0
    bottomPadding: M3.classic ? 4 : 0
    hoverEnabled: false
    focusPolicy: Qt.NoFocus

    contentItem: Item {
        implicitWidth: 112
        implicitHeight: M3.classic ? 1 : 10

        Rectangle {
            visible: M3.classic
            anchors.fill: parent
            color: M3.outlineVariant
        }
    }
}
