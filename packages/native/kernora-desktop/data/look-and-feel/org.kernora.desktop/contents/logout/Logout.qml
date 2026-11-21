/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2014 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import org.kde.plasma.private.sessions
import org.kernora.m3
import "timer.js" as AutoTriggerTimer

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

    property real timeout: 30
    property real remainingTime: root.timeout

    readonly property bool showAllOptions: sdtype === ShutdownType.ShutdownTypeDefault
    readonly property color ink: "#ffffff"
    property bool keyboardUsed: false

    function ui(text: string): string {
        return i18nd("kernora-ui", text);
    }

    property var currentAction: {
        switch (sdtype) {
        case ShutdownType.ShutdownTypeReboot:
            return () => softwareUpdatePending ? rebootUpdateRequested() : rebootRequested();
        case ShutdownType.ShutdownTypeHalt:
            return () => softwareUpdatePending ? haltUpdateRequested() : haltRequested();
        default:
            return () => logoutRequested();
        }
    }
    onRemainingTimeChanged: {
        if (remainingTime <= 0) {
            (currentAction)();
        }
    }
    Timer {
        id: countDown
        running: !root.showAllOptions
        repeat: true
        interval: 1000
        onTriggered: root.remainingTime--
        Component.onCompleted: AutoTriggerTimer.addCancelAutoTriggerCallback(() => countDown.running = false)
    }

    readonly property var actions: {
        const all = [];
        const halt = sdtype === ShutdownType.ShutdownTypeHalt;
        const reboot = sdtype === ShutdownType.ShutdownTypeReboot;
        const none = sdtype === ShutdownType.ShutdownTypeNone;
        if (showAllOptions) {
            all.push({ icon: "system-lock-screen", text: ui("Lock"), run: () => root.lockScreenRequested() });
        }
        if (spdMethods.SuspendState && showAllOptions) {
            all.push({ icon: "system-suspend", text: ui("Sleep"), run: () => root.suspendRequested(2) });
        }
        if (spdMethods.HibernateState && showAllOptions) {
            all.push({ icon: "system-suspend-hibernate", text: ui("Hibernate"), run: () => root.suspendRequested(4) });
        }
        if (canLogout && (none || showAllOptions)) {
            all.push({ icon: "system-log-out", text: ui("Sign out"), run: () => root.logoutRequested(), primary: none });
        }
        if (maysd && (reboot || showAllOptions)) {
            if (softwareUpdatePending) {
                all.push({ icon: "system-reboot-update", text: ui("Update and restart"), run: () => root.rebootUpdateRequested(), primary: reboot });
            }
            all.push({ icon: "system-reboot", text: ui("Restart"), run: () => root.rebootRequested(), primary: reboot && !softwareUpdatePending });
        }
        if (maysd && (halt || showAllOptions)) {
            if (softwareUpdatePending) {
                all.push({ icon: "system-shutdown-update", text: ui("Update and power off"), run: () => root.haltUpdateRequested(), primary: halt });
            }
            all.push({ icon: "system-shutdown", text: ui("Power off"), run: () => root.haltRequested(), primary: halt && !softwareUpdatePending });
        }
        return all;
    }
    property int focusIndex: {
        const primary = actions.findIndex(action => action.primary);
        if (primary >= 0) {
            return primary;
        }
        const off = actions.findIndex(action => action.icon === "system-shutdown");
        return Math.max(0, off);
    }

    readonly property real cellWidth: 120
    readonly property real buttonSize: 96
    readonly property int columns: Math.max(1, Math.min(actions.length, Math.floor((width - 48 + grid.columnSpacing) / (cellWidth + grid.columnSpacing))))

    function move(step: int): void {
        if (actions.length > 0) {
            focusIndex = Math.max(0, Math.min(actions.length - 1, focusIndex + step));
        }
    }

    Keys.onPressed: event => {
        AutoTriggerTimer.cancelAutoTrigger();
        if (event.key === Qt.Key_Escape) {
            root.cancelRequested();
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

    SessionsModel {
        id: sessionsModel
        includeUnusedSessions: false
    }

    Rectangle {
        id: scrim
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.5)
        opacity: 0
        Component.onCompleted: opacity = 1
        Behavior on opacity {
            NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandardDecelerate }
        }
    }
    MouseArea {
        anchors.fill: parent
        onClicked: root.cancelRequested()
    }

    ColumnLayout {
        id: content
        anchors.centerIn: parent
        width: Math.min(root.width - 48, Math.max(grid.implicitWidth, 600))
        spacing: 0

        MText {
            Layout.fillWidth: true
            Layout.bottomMargin: 32
            visible: countDown.running
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            role: "headlineSmall"
            color: root.ink
            text: {
                switch (sdtype) {
                case ShutdownType.ShutdownTypeReboot:
                    return softwareUpdatePending
                        ? i18ndp("plasma_lookandfeel_org.kde.lookandfeel", "Installing software updates and restarting in 1 second", "Installing software updates and restarting in %1 seconds", root.remainingTime)
                        : i18ndp("plasma_lookandfeel_org.kde.lookandfeel", "Restarting in 1 second", "Restarting in %1 seconds", root.remainingTime);
                case ShutdownType.ShutdownTypeNone:
                    return i18ndp("plasma_lookandfeel_org.kde.lookandfeel", "Logging out in 1 second", "Logging out in %1 seconds", root.remainingTime);
                default:
                    return softwareUpdatePending
                        ? i18ndp("plasma_lookandfeel_org.kde.lookandfeel", "Installing software updates and shutting down in 1 second", "Installing software updates and shutting down in %1 seconds", root.remainingTime)
                        : i18ndp("plasma_lookandfeel_org.kde.lookandfeel", "Shutting down in 1 second", "Shutting down in %1 seconds", root.remainingTime);
                }
            }
        }

        Grid {
            id: grid
            Layout.alignment: Qt.AlignHCenter
            columns: root.columns
            columnSpacing: 16
            rowSpacing: 24
            Repeater {
                model: root.actions
                delegate: PowerButton {}
            }
        }

        ColumnLayout {
            id: notes
            Layout.fillWidth: true
            Layout.maximumWidth: 480
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: notes.visibleCount > 0 ? 32 : 0
            spacing: 8
            readonly property int visibleCount: (otherUsers.visible ? 1 : 0) + (firmware.visible ? 1 : 0) + (bootMenu.visible ? 1 : 0)
            Note {
                id: otherUsers
                visible: sessionsModel.count > 1 && (sdtype !== ShutdownType.ShutdownTypeNone || root.showAllOptions)
                text: i18ndp("plasma_lookandfeel_org.kde.lookandfeel",
                             "One other user is currently logged in. If the computer is shut down or restarted, that user may lose work.",
                             "%1 other users are currently logged in. If the computer is shut down or restarted, those users may lose work.",
                             sessionsModel.count - 1)
            }
            Note {
                id: firmware
                visible: rebootToFirmwareSetup
                text: i18nd("plasma_lookandfeel_org.kde.lookandfeel", "When restarted, the computer will enter the firmware setup screen.")
            }
            Note {
                id: bootMenu
                visible: rebootToBootLoaderMenu
                text: i18nd("plasma_lookandfeel_org.kde.lookandfeel", "When restarted, the computer will enter the boot loader menu.")
            }
        }

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 32
            visible: countDown.running
            implicitWidth: cancelLabel.implicitWidth + 48
            implicitHeight: 48
            radius: height / 2
            color: M3.surfaceContainerHighest
            MText {
                id: cancelLabel
                anchors.centerIn: parent
                role: "labelLarge"
                color: M3.surfaceContent
                text: root.ui("Cancel")
            }
            MStateLayer {
                radius: parent.radius
                color: M3.surfaceContent
                hovered: cancelMouse.containsMouse
                pressed: cancelMouse.pressed
                pressPoint: Qt.point(cancelMouse.mouseX, cancelMouse.mouseY)
            }
            MouseArea {
                id: cancelMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.cancelRequested()
            }
        }
    }

    component Note: MText {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        role: "bodyMedium"
        color: root.ink
        opacity: 0.8
    }

    component PowerButton: Item {
        id: cell
        required property var modelData
        required property int index
        readonly property bool primary: modelData.primary === true
        readonly property bool ringShown: primary && countDown.running
        readonly property bool focused: root.focusIndex === index && root.keyboardUsed
        readonly property color fill: primary ? M3.primary : M3.surfaceContainerHighest
        readonly property color glyph: primary ? M3.primaryContent : M3.surfaceContent

        property real ring: root.remainingTime / root.timeout
        Behavior on ring { NumberAnimation { duration: 1000 } }

        width: root.cellWidth
        height: root.buttonSize + label.anchors.topMargin + label.implicitHeight
        opacity: 0
        scale: 0.8

        Component.onCompleted: appear.start()
        SequentialAnimation {
            id: appear
            PauseAnimation { duration: Math.round(cell.index * 30 * M3.motionScale) }
            ParallelAnimation {
                NumberAnimation { target: cell; property: "opacity"; to: 1; duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandardDecelerate }
                NumberAnimation { target: cell; property: "scale"; to: 1; duration: M3.durationMedium4; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
            }
        }

        MMorph { id: hoverMorph; active: (mouse.containsMouse || cell.focused) && !cell.ringShown }
        MMorph { id: pressMorph; active: mouse.pressed }

        Rectangle {
            id: button
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.buttonSize
            height: root.buttonSize
            readonly property real half: width / 2
            radius: Math.max(0, half - (half - 28) * hoverMorph.value - (28 - 20) * pressMorph.value)
            color: cell.fill

            MStateLayer {
                radius: button.radius
                color: cell.glyph
                hovered: mouse.containsMouse
                pressed: mouse.pressed
                pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
            }
            MIcon {
                anchors.centerIn: parent
                size: 32
                source: cell.modelData.icon
                color: cell.glyph
            }
        }

        Rectangle {
            anchors.centerIn: button
            width: button.width + 8
            height: button.height + 8
            radius: button.radius + 4
            color: "transparent"
            border.width: 2
            border.color: root.ink
            visible: cell.focused
        }

        Shape {
            anchors.centerIn: button
            width: button.width + 16
            height: button.height + 16
            visible: cell.ringShown
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Qt.rgba(1, 1, 1, 0.24)
                strokeWidth: 4
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: (root.buttonSize + 16) / 2
                    centerY: (root.buttonSize + 16) / 2
                    radiusX: (root.buttonSize + 16) / 2 - 2
                    radiusY: radiusX
                    startAngle: -90
                    sweepAngle: 360
                }
            }
            ShapePath {
                strokeColor: M3.primary
                strokeWidth: 4
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: (root.buttonSize + 16) / 2
                    centerY: (root.buttonSize + 16) / 2
                    radiusX: (root.buttonSize + 16) / 2 - 2
                    radiusY: radiusX
                    startAngle: -90
                    sweepAngle: 360 * Math.max(0, cell.ring)
                }
            }
        }

        MText {
            id: label
            anchors.top: button.bottom
            anchors.topMargin: cell.ringShown ? 20 : 12
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            role: "labelLarge"
            color: root.ink
            text: cell.modelData.text
        }

        MouseArea {
            id: mouse
            x: button.x
            y: button.y
            width: button.width
            height: label.y + label.height
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onEntered: {
                root.keyboardUsed = false;
                root.focusIndex = cell.index;
            }
            onClicked: cell.modelData.run()
        }
    }
}
