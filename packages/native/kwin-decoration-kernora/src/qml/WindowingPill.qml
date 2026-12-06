// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-FileCopyrightText: 2024 The Android Open Source Project
// SPDX-License-Identifier: GPL-3.0-or-later AND Apache-2.0

import QtQuick
import org.kde.kwin as KWin
import org.kernora.m3

Item {
    id: pill

    required property var client
    required property QtObject controller
    required property bool maximized
    required property bool maximizable
    required property bool split
    property color ink: M3.surfaceContent

    signal activated(var action)

    readonly property real gap: (width - 48 * 3) / 4
    readonly property string fullscreenPath: "M3.333,15H16.667V5H3.333V15ZM18.333,15C18.333,15.917 17.583,16.667 16.667,16.667H3.333C2.417,16.667 1.667,15.917 1.667,15V5C1.667,4.083 2.417,3.333 3.333,3.333H16.667C17.583,3.333 18.333,4.083 18.333,5V15ZM5,6.667H15V13.333H5V6.667Z"
    readonly property string splitPath: "M17.333,15H4V5H17.333V15ZM17.333,16.667C18.25,16.667 19,15.917 19,15V5C19,4.083 18.25,3.333 17.333,3.333H4C3.083,3.333 2.333,4.083 2.333,5V15C2.333,15.917 3.083,16.667 4,16.667H17.333ZM9.833,6.667H5.667V13.333H9.833V6.667ZM11.5,6.667H15.667V13.333H11.5V6.667Z"
    readonly property string desktopPath: "M16.667,15H3.333V5H16.667V15ZM16.667,16.667C17.583,16.667 18.333,15.917 18.333,15V5C18.333,4.083 17.583,3.333 16.667,3.333H3.333C2.417,3.333 1.667,4.083 1.667,5V15C1.667,15.917 2.417,16.667 3.333,16.667H16.667ZM15,6.667H9.167V8.333H13.333V10H15V6.667ZM5,9.167H12.5V13.333H5V9.167Z"

    component WindowingButton: Item {
        id: button
        property string path
        property real viewWidth: 20
        property bool selected: false
        property real insetLeft: 2
        property real insetRight: 2
        signal activated
        width: 48
        height: 48
        y: (pill.height - height) / 2
        Rectangle {
            x: button.insetLeft
            y: 2
            width: parent.width - button.insetLeft - button.insetRight
            height: parent.height - 4
            radius: 24
            color: M3.withAlpha(pill.ink, area.containsMouse ? 0.11 : area.pressed ? 0.15 : 0)
        }
        Glyph {
            x: 14
            width: 20
            height: 20 * 20 / button.viewWidth
            anchors.verticalCenter: parent.verticalCenter
            path: button.path
            viewWidth: button.viewWidth
            tint: area.pressed ? pill.ink : button.selected ? M3.primary : pill.ink
        }
        MouseArea {
            id: area
            anchors.fill: parent
            enabled: button.enabled
            hoverEnabled: true
            onClicked: button.activated()
        }
    }

    WindowingButton {
        x: pill.gap
        insetLeft: 4
        insetRight: 0
        path: pill.fullscreenPath
        selected: pill.maximized
        enabled: !pill.maximized && pill.maximizable
        onActivated: pill.activated(() => {
            if (pill.client && pill.split) {
                pill.client.tile = null;
            }
            pill.controller.setMaximized(true);
        })
    }

    WindowingButton {
        x: pill.gap * 2 + 48
        path: pill.splitPath
        viewWidth: 21
        selected: pill.split && !pill.maximized
        enabled: !selected
        onActivated: pill.activated(() => {
            if (pill.client) {
                KWin.Workspace.activeWindow = pill.client;
                KWin.Workspace.slotWindowQuickTileRight();
            }
        })
    }

    WindowingButton {
        x: pill.gap * 3 + 48 * 2
        insetLeft: 0
        insetRight: 4
        path: pill.desktopPath
        selected: !pill.split && !pill.maximized
        enabled: !selected
        onActivated: pill.activated(() => {
            if (pill.maximized) {
                pill.controller.setMaximized(false);
            } else if (pill.client) {
                pill.client.tile = null;
            }
        })
    }
}
