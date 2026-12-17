/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import "m3"

Item {
    id: bar

    property Item grid: null
    property real collapsed: 0
    property bool layoutTab: false

    signal back()

    readonly property real rowHeight: 64
    readonly property real expandedHeight: Math.max(72, titles.implicitHeight + 16)
    readonly property real fullHeight: 8 + rowHeight + expandedHeight + 8
    readonly property real fraction: Math.max(0, Math.min(1, collapsed / expandedHeight))
    readonly property bool canUndo: grid !== null && grid.canUndo && !layoutTab
    readonly property bool canRemove: grid !== null && grid.selected.length > 0
    readonly property bool placing: grid !== null && grid.placing

    implicitHeight: fullHeight - expandedHeight * fraction

    function topTitleAlpha(x: real): real {
        let low = 0;
        let high = 1;
        let t = x;
        for (let i = 0; i < 20; ++i) {
            const u = 1 - t;
            const value = 3 * u * u * t * 0.8 + 3 * u * t * t * 0.8 + t * t * t;
            if (value < x) {
                low = t;
            } else {
                high = t;
            }
            t = (low + high) / 2;
        }
        const u = 1 - t;
        return 3 * u * t * t * 0.15 + t * t * t;
    }

    component IconAction: Item {
        id: action

        property string icon
        property string text
        property color container: "transparent"

        signal clicked()

        width: 48
        height: 48
        activeFocusOnTab: visible
        Accessible.role: Accessible.Button
        Accessible.name: text
        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed: clicked()

        Rectangle {
            id: actionShape
            anchors.centerIn: parent
            width: 40
            height: 40
            radius: 20
            color: action.container

            MIcon {
                anchors.centerIn: parent
                size: 24
                source: action.icon
                color: M3.surfaceContent
            }
            MStateLayer {
                radius: actionShape.radius
                color: M3.surfaceContent
                hovered: actionMouse.containsMouse
                pressed: actionMouse.pressed
                focused: action.activeFocus
                pressPoint: Qt.point(actionMouse.mouseX - 4, actionMouse.mouseY - 4)
            }
        }
        MouseArea {
            id: actionMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: action.clicked()
        }
    }

    Item {
        id: topRow
        y: 8
        width: parent.width
        height: bar.rowHeight
        z: 1

        IconAction {
            id: backAction
            x: 4
            anchors.verticalCenter: parent.verticalCenter
            icon: "go-previous"
            text: i18n("Back")
            onClicked: bar.back()
        }

        MText {
            anchors.left: backAction.right
            anchors.leftMargin: 4
            anchors.right: actions.left
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            role: "headlineMediumEmphasized"
            color: M3.surfaceContent
            text: i18n("Edit tiles")
            elide: Text.ElideRight
            maximumLineCount: 1
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 18
            opacity: bar.topTitleAlpha(bar.fraction)
            visible: opacity > 0.01
        }

        Row {
            id: actions
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            opacity: bar.layoutTab ? 0 : 1
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandard }
            }

            IconAction {
                anchors.verticalCenter: parent.verticalCenter
                icon: "edit-undo"
                text: i18n("Undo")
                container: M3.surface
                opacity: bar.canUndo ? 1 : 0
                visible: opacity > 0
                enabled: bar.canUndo
                onClicked: bar.grid.undo()

                Behavior on opacity {
                    NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandard }
                }
            }

            Item {
                id: removeAction
                anchors.verticalCenter: parent.verticalCenter
                width: removeLabel.implicitWidth + 20
                height: Math.round(removeLabel.implicitHeight * 17.7 / 20) + 20
                activeFocusOnTab: bar.canRemove
                Accessible.role: Accessible.Button
                Accessible.name: removeLabel.text
                Keys.onReturnPressed: if (bar.canRemove) bar.grid.removeSelected()
                Keys.onSpacePressed: if (bar.canRemove) bar.grid.removeSelected()

                Rectangle {
                    id: removeShape
                    anchors.fill: parent
                    radius: height / 2
                    color: bar.canRemove ? M3.primary : M3.withAlpha(M3.surfaceContent, 0.1)
                    Behavior on color {
                        ColorAnimation { duration: 300; easing.type: Easing.Bezier; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
                    }
                }
                MText {
                    id: removeLabel
                    anchors.centerIn: parent
                    role: "plainLabelLarge"
                    color: bar.canRemove ? M3.primaryContent : M3.withAlpha(M3.surfaceContent, 0.38)
                    text: i18n("Remove")
                    Behavior on color {
                        ColorAnimation { duration: 300; easing.type: Easing.Bezier; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
                    }
                }
                MStateLayer {
                    radius: removeShape.radius
                    color: M3.primaryContent
                    hovered: removeMouse.containsMouse && bar.canRemove
                    pressed: removeMouse.pressed && bar.canRemove
                    focused: removeAction.activeFocus
                    pressPoint: Qt.point(removeMouse.mouseX, removeMouse.mouseY)
                }
                MouseArea {
                    id: removeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: bar.canRemove
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bar.grid.removeSelected()
                }
            }
        }
    }

    Item {
        id: bottomRow
        y: topRow.y + topRow.height
        width: parent.width
        height: bar.expandedHeight * (1 - bar.fraction)
        clip: true

        Column {
            id: titles
            x: 16
            width: parent.width - 32
            anchors.bottom: parent.bottom
            anchors.bottomMargin: -1
            spacing: -1.5
            opacity: 1 - bar.fraction

            MText {
                width: parent.width
                role: "headlineMediumEmphasized"
                color: M3.surfaceContent
                text: i18n("Edit tiles")
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            MText {
                id: subtitle

                readonly property string wanted: bar.layoutTab ? i18n("Drag to reorder layout")
                    : bar.placing ? i18n("Tap to position tile") : i18n("Select tiles to rearrange and resize")

                width: parent.width
                role: "plainBodyMedium"
                color: M3.surfaceContent
                wrapMode: Text.Wrap
                Component.onCompleted: text = wanted
                onWantedChanged: {
                    if (M3.motionScale <= 0) {
                        text = wanted;
                        return;
                    }
                    swap.restart();
                }

                SequentialAnimation {
                    id: swap
                    NumberAnimation { target: subtitle; property: "opacity"; to: 0; duration: Math.round(90 * M3.motionScale) }
                    ScriptAction { script: subtitle.text = subtitle.wanted }
                    PropertyAction { target: subtitle; property: "scale"; value: 0.92 }
                    ParallelAnimation {
                        NumberAnimation { target: subtitle; property: "opacity"; to: 1; duration: Math.round(220 * M3.motionScale); easing.type: Easing.Linear }
                        NumberAnimation { target: subtitle; property: "scale"; to: 1; duration: Math.round(220 * M3.motionScale); easing.type: Easing.Bezier; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
                    }
                }
            }
        }
    }
}
