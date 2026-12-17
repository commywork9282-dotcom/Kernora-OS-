/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2021 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

FocusScope {
    id: menu

    property var actions: []
    property int maxColumns: 2
    property int focusIndex: 0
    property bool keyboardUsed: false
    readonly property real buttonSize: 96
    readonly property real gap: 24
    readonly property int columns: actions.length === maxColumns + 1 && maxColumns > 2
        ? maxColumns - 1 : Math.max(1, Math.min(actions.length, maxColumns))
    readonly property var rows: {
        const all = [];
        for (let i = 0; i < actions.length; i += columns) {
            const row = [];
            for (let j = i; j < Math.min(actions.length, i + columns); ++j) {
                row.push(j);
            }
            all.push(row);
        }
        return all;
    }

    signal dismissed()

    implicitWidth: grid.implicitWidth + 2 * gap
    implicitHeight: grid.implicitHeight + 2 * gap

    function move(step: int): void {
        if (actions.length > 0) {
            keyboardUsed = true;
            focusIndex = Math.max(0, Math.min(actions.length - 1, focusIndex + step));
        }
    }

    Keys.onPressed: event => {
        switch (event.key) {
        case Qt.Key_Escape:
            menu.dismissed();
            break;
        case Qt.Key_Left:
        case Qt.Key_Backtab:
            move(-1);
            break;
        case Qt.Key_Right:
        case Qt.Key_Tab:
            move(1);
            break;
        case Qt.Key_Up:
            move(-columns);
            break;
        case Qt.Key_Down:
            move(columns);
            break;
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
            if (actions.length > 0) {
                actions[focusIndex].run();
            }
            break;
        default:
            return;
        }
        event.accepted = true;
    }

    Column {
        id: grid
        anchors.centerIn: parent
        spacing: menu.gap

        Repeater {
            model: menu.rows
            delegate: Row {
                id: line
                required property var modelData
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: menu.gap

                Repeater {
                    model: line.modelData
                    delegate: PowerButton {}
                }
            }
        }
    }

    component PowerButton: Item {
        id: cell
        required property int modelData
        readonly property var action: menu.actions[modelData]

        implicitWidth: menu.buttonSize
        implicitHeight: menu.buttonSize + 8 + caption.height
        Accessible.role: Accessible.Button
        Accessible.name: action.text
        Accessible.onPressAction: action.run()

        scale: mouse.pressed ? 0.97 : 1
        Behavior on scale {
            NumberAnimation { duration: Math.max(1, Math.round((mouse.pressed ? 50 : 250) * M3.motionScale)) }
        }

        Rectangle {
            id: button
            width: menu.buttonSize
            height: menu.buttonSize
            radius: width / 2
            color: M3.surfaceContainerHighest

            MStateLayer {
                radius: button.radius
                color: M3.surfaceContent
                hovered: mouse.containsMouse && !mouse.pressed
            }
            MIcon {
                anchors.centerIn: parent
                size: 20
                source: cell.action.icon
                color: M3.surfaceContent
            }
            MFocusRing {
                shown: menu.keyboardUsed && menu.focusIndex === cell.modelData
            }
        }

        Item {
            id: caption
            readonly property bool runs: label.implicitWidth > width
            readonly property real lap: label.implicitWidth + width / 3
            anchors.top: button.bottom
            anchors.topMargin: 8
            width: parent.width
            height: Math.round(label.implicitHeight * 19 / 20)
            clip: runs
            layer.enabled: runs
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: fade
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }

            Row {
                id: strip
                x: caption.runs ? 0 : (caption.width - label.implicitWidth) / 2
                anchors.verticalCenter: parent.verticalCenter
                spacing: caption.width / 3

                MText {
                    id: label
                    role: M3.classic ? "bodyMedium" : "labelLargeEmphasized"
                    elide: Text.ElideNone
                    text: cell.action.text
                }
                MText {
                    visible: caption.runs
                    role: M3.classic ? "bodyMedium" : "labelLargeEmphasized"
                    elide: Text.ElideNone
                    text: cell.action.text
                }
            }
            SequentialAnimation {
                running: caption.runs && M3.motionScale > 0 && menu.visible
                loops: Animation.Infinite
                PauseAnimation { duration: 1200 }
                NumberAnimation {
                    target: strip
                    property: "x"
                    from: 0
                    to: -caption.lap
                    duration: Math.round(caption.lap / 30 * 1000)
                }
                PropertyAction {
                    target: strip
                    property: "x"
                    value: 0
                }
            }
        }
        Rectangle {
            id: fade
            anchors.fill: caption
            visible: false
            layer.enabled: caption.runs
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: strip.x < 0 ? "#00ffffff" : "#ffffffff" }
                GradientStop { position: 0.125; color: "#ffffffff" }
                GradientStop { position: 0.875; color: "#ffffffff" }
                GradientStop { position: 1; color: "#00ffffff" }
            }
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onEntered: {
                menu.keyboardUsed = false;
                menu.focusIndex = cell.modelData;
            }
            onClicked: cell.action.run()
        }
    }
}
