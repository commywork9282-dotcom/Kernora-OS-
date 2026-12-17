/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

Rectangle {
    property real corner: height / 2
    property bool shown: parent.activeFocus

    anchors.fill: parent
    anchors.margins: -3.5
    visible: shown && !M3.classic
    radius: corner + 3.5
    color: "transparent"
    border.width: 3
    border.color: M3.secondary
    antialiasing: true
}
