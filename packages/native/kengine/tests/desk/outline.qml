// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kwin

QtObject {
    readonly property Window view: Window {
        property bool __kwin_outline: true
        readonly property rect whole: Workspace.clientArea(Workspace.FullScreenArea, Workspace.screenAt(Qt.point(0, 0)), Workspace.currentDesktop)

        flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint | Qt.WindowTransparentForInput
        color: "transparent"
        x: whole.x
        y: whole.y
        width: whole.width
        height: whole.height
        visible: outline.active

        Rectangle {
            x: outline.geometry.x
            y: outline.geometry.y
            width: outline.geometry.width
            height: outline.geometry.height
            color: "#0000ff"
        }
    }
}
