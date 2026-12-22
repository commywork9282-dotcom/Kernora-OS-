/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

Item {
    id: plate

    property color color
    property real topRadius: 0
    property real bottomRadius: 0
    property real below: 0
    property bool loose: false

    readonly property real topLeftRadius: topRadius
    readonly property real bottomLeftRadius: bottomRadius
    readonly property real full: height + below
    readonly property real squeeze: loose ? 1 : Math.min(1, full / Math.max(1, topRadius + bottomRadius))
    readonly property real topCorner: topRadius * squeeze
    readonly property real bottomCorner: bottomRadius * squeeze
    readonly property bool simple: below <= 0 && Math.max(topCorner, bottomCorner) * 2 <= full
    readonly property real split: {
        const ratio = Screen.devicePixelRatio;
        return Math.max(0, Math.min(height, Math.round((topCorner + full - bottomCorner) / 2 * ratio) / ratio));
    }

    Rectangle {
        anchors.fill: parent
        visible: plate.simple
        color: plate.color
        topLeftRadius: plate.topCorner
        topRightRadius: plate.topCorner
        bottomLeftRadius: plate.bottomCorner
        bottomRightRadius: plate.bottomCorner
    }

    Loader {
        anchors.fill: parent
        active: !plate.simple && plate.height > 0
        sourceComponent: Item {
            Item {
                width: parent.width
                height: plate.split
                clip: true

                Rectangle {
                    width: parent.width
                    height: parent.height + 2 * plate.topCorner
                    color: plate.color
                    topLeftRadius: plate.topCorner
                    topRightRadius: plate.topCorner
                }
            }
            Item {
                y: plate.split
                width: parent.width
                height: plate.height - plate.split
                visible: height > 0
                clip: true

                Rectangle {
                    y: -2 * plate.bottomCorner
                    width: parent.width
                    height: plate.full - plate.split - y
                    color: plate.color
                    bottomLeftRadius: plate.bottomCorner
                    bottomRightRadius: plate.bottomCorner
                }
            }
        }
    }
}
