/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2021 The Android Open Source Project
    SPDX-FileCopyrightText: 2014 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import org.kde.plasma.private.sessions
import org.kernora.m3

Item {
    id: root
    height: screenGeometry.height
    width: screenGeometry.width
    focus: true

    signal logoutRequested()
    signal haltRequested()
    signal haltUpdateRequested()
    signal suspendRequested(int spdMethod)
    signal rebootRequested()
    signal rebootRequested2(int opt)
    signal rebootUpdateRequested()
    signal cancelRequested()
    signal lockScreenRequested()
    signal cancelSoftwareUpdateRequested()

    property alias backgroundColor: scrim.color
    property bool keyboardUsed: false

    function ui(text: string): string {
        return i18nd("kernora-ui", text);
    }

    readonly property var actions: {
        const all = [];
        all.push({ icon: "system-lock-screen", text: ui("Lock"), run: () => root.lockScreenRequested() });
        if (maysd) {
            if (softwareUpdatePending) {
                all.push({ icon: "system-shutdown-update", text: ui("Update and power off"), run: () => root.haltUpdateRequested() });
            }
            all.push({ icon: "system-shutdown", text: ui("Power off"), run: () => root.haltRequested() });
            if (softwareUpdatePending) {
                all.push({ icon: "system-reboot-update", text: ui("Update and restart"), run: () => root.rebootUpdateRequested() });
            }
            all.push({ icon: "system-reboot", text: ui("Restart"), run: () => root.rebootRequested() });
        }
        if (spdMethods.SuspendState) {
            all.push({ icon: "system-suspend", text: ui("Sleep"), run: () => root.suspendRequested(2) });
        }
        if (spdMethods.HibernateState) {
            all.push({ icon: "system-suspend-hibernate", text: ui("Hibernate"), run: () => root.suspendRequested(4) });
        }
        if (canLogout) {
            all.push({ icon: "system-log-out", text: ui("Sign out"), run: () => root.logoutRequested() });
        }
        return all;
    }
    property int focusIndex: {
        const wanted = sdtype === ShutdownType.ShutdownTypeReboot ? "system-reboot"
            : sdtype === ShutdownType.ShutdownTypeNone ? "system-log-out" : "system-shutdown";
        return Math.max(0, actions.findIndex(action => action.icon === wanted));
    }

    readonly property real buttonSize: 96
    readonly property int columns: Math.max(1, Math.min(actions.length, width >= 600 ? 3 : 2))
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

    function move(step: int): void {
        if (actions.length > 0) {
            focusIndex = Math.max(0, Math.min(actions.length - 1, focusIndex + step));
        }
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) {
            root.leave();
        } else if (event.key === Qt.Key_Left) {
            keyboardUsed = true;
            move(-1);
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_Tab) {
            keyboardUsed = true;
            move(1);
        } else if (event.key === Qt.Key_Backtab) {
            keyboardUsed = true;
            move(-1);
        } else if (event.key === Qt.Key_Up) {
            keyboardUsed = true;
            move(-columns);
        } else if (event.key === Qt.Key_Down) {
            keyboardUsed = true;
            move(columns);
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            if (actions.length > 0) {
                actions[focusIndex].run();
            }
        } else {
            return;
        }
        event.accepted = true;
    }

    property real entered: 0
    NumberAnimation on entered {
        from: 0
        to: 1
        duration: Math.max(1, Math.round(220 * M3.motionScale))
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingStandard
    }

    property real gone: 0
    readonly property real shown: entered * (1 - gone)
    NumberAnimation {
        id: leaving
        target: root
        property: "gone"
        from: 0
        to: 1
        duration: Math.max(1, Math.round(150 * M3.motionScale))
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingStandardAccelerate
        onFinished: root.cancelRequested()
    }
    function leave(): void {
        if (!leaving.running && gone === 0) {
            leaving.start();
        }
    }

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.6)
        opacity: root.shown
    }
    MouseArea {
        anchors.fill: parent
        onClicked: root.leave()
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        anchors.horizontalCenterOffset: Math.round(20 * (1 - root.entered) - 10 * root.gone)
        opacity: root.shown
        width: grid.implicitWidth + 48
        height: grid.implicitHeight + 48
        radius: M3.classic ? M3.cornerDialog : 28
        color: M3.classic ? M3.surfaceContainerLow : M3.dark ? Qt.tint(M3.surfaceContainerHigh, M3.withAlpha(M3.primaryContent, 0.55)) : M3.primaryContainer

        MouseArea {
            anchors.fill: parent
        }

        Column {
            id: grid
            anchors.centerIn: parent
            spacing: 24
            Repeater {
                model: root.rows
                delegate: Row {
                    required property var modelData
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 24
                    Repeater {
                        model: parent.modelData
                        delegate: PowerButton {}
                    }
                }
            }
        }
    }

    component PowerButton: Item {
        id: cell
        required property int modelData
        readonly property int index: modelData
        readonly property var action: root.actions[modelData]
        readonly property bool focused: root.focusIndex === index && root.keyboardUsed

        implicitWidth: Math.max(root.buttonSize, Math.min(label.implicitWidth, 160))
        implicitHeight: root.buttonSize + 8 + label.implicitHeight

        scale: mouse.pressed ? 0.97 : 1
        Behavior on scale {
            NumberAnimation {
                duration: Math.max(1, Math.round((mouse.pressed ? 50 : 250) * M3.motionScale))
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }

        Rectangle {
            id: button
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.buttonSize
            height: root.buttonSize
            radius: width / 2
            color: M3.surfaceContainerHighest

            MStateLayer {
                radius: button.radius
                color: M3.surfaceContent
                hovered: mouse.containsMouse
                pressed: mouse.pressed
                pressPoint: Qt.point(mouse.mouseX - button.x, mouse.mouseY)
            }
            MIcon {
                anchors.centerIn: parent
                size: 20
                source: cell.action.icon
                color: M3.surfaceContent
            }
        }

        Rectangle {
            anchors.centerIn: button
            width: button.width + 8
            height: button.height + 8
            radius: width / 2
            color: "transparent"
            border.width: 2
            border.color: M3.secondary
            visible: cell.focused
        }

        MText {
            id: label
            anchors.top: button.bottom
            anchors.topMargin: 8
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            maximumLineCount: 1
            elide: Text.ElideRight
            role: "bodyMedium"
            color: M3.surfaceContent
            text: cell.action.text
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onEntered: {
                root.keyboardUsed = false;
                root.focusIndex = cell.index;
            }
            onClicked: cell.action.run()
        }
    }
}
