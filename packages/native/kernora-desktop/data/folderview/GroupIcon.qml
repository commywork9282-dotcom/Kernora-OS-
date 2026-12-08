/*
    SPDX-FileCopyrightText: 2017-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import org.kernora.m3
import "FolderPreview.js" as FolderPreview

Item {
    id: icon

    property var apps: []
    property string shape: "circle"
    property int hidden: -1
    readonly property real side: Math.min(width, height)
    readonly property real area: FolderPreview.backgroundSide(side)
    readonly property real bgX: Math.round((width - area) / 2)
    readonly property real bgY: Math.round((height - area) / 2)
    readonly property int shown: Math.min(apps.length, 4)
    property int laid: 0
    property int fromCount: 0
    property real move: 1

    onShownChanged: {
        moving.stop();
        if (icon.laid > 0 && icon.shown > 0 && icon.laid !== icon.shown && M3.motionScale > 0) {
            icon.fromCount = icon.laid;
            icon.move = 0;
            moving.duration = Math.max(1, Math.round(400 * M3.motionScale));
            moving.start();
        } else {
            icon.fromCount = icon.shown;
            icon.move = 1;
        }
        icon.laid = icon.shown;
    }

    Component.onCompleted: {
        icon.laid = icon.shown;
        icon.fromCount = icon.shown;
    }

    NumberAnimation {
        id: moving
        target: icon
        property: "move"
        from: 0
        to: 1
        easing.type: Easing.InOutSine
    }

    Rectangle {
        x: icon.bgX
        y: icon.bgY
        width: icon.area
        height: icon.area
        radius: FolderPreview.radius(icon.shape, icon.area)
        color: FolderPreview.previewColor(M3)
        antialiasing: true
    }

    Repeater {
        model: 4

        delegate: Kirigami.Icon {
            id: mini

            required property int index
            readonly property var to: FolderPreview.preview(index, icon.shown, icon.area)
            readonly property var from: index < icon.fromCount ? FolderPreview.preview(index, icon.fromCount, icon.area) : to
            readonly property real size: from.size + (to.size - from.size) * icon.move

            visible: index < icon.shown && index !== icon.hidden
            z: 4 - index
            x: icon.bgX + from.x + (to.x - from.x) * icon.move
            y: icon.bgY + from.y + (to.y - from.y) * icon.move
            width: size
            height: size
            source: index < icon.apps.length && String(icon.apps[index]).length > 0 ? String(icon.apps[index]) : "application-x-executable"
            fallback: "application-x-executable"
            isMask: false
            roundToIconSize: false
            smooth: true
            animated: false
        }
    }
}
