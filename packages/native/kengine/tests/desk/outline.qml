// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kwin

QtObject {
    readonly property Window view: Window {
        property bool __kwin_outline: true
        property bool fading: false
        readonly property rect whole: Workspace.clientArea(Workspace.FullScreenArea, Workspace.screenAt(Qt.point(outline.geometry.x + outline.geometry.width / 2, outline.geometry.y + outline.geometry.height / 2)), Workspace.currentDesktop)

        flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint | Qt.WindowTransparentForInput
        color: "transparent"
        x: whole.x
        y: whole.y
        width: whole.width
        height: whole.height
        visible: outline.active || fading

        Timer {
            id: fade
            interval: 2000
            onTriggered: view.fading = false
        }

        Connections {
            target: outline
            function onActiveChanged() {
                view.fading = true;
                fade.restart();
            }
        }

        Rectangle {
            visible: outline.active
            x: outline.geometry.x - view.x
            y: outline.geometry.y - view.y
            width: outline.geometry.width
            height: outline.geometry.height
            color: "#0000ff"
        }
    }
}
