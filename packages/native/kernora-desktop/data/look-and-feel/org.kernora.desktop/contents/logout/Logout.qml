/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2021 The Android Open Source Project
    SPDX-FileCopyrightText: 2014 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Shapes
import org.kde.plasma.private.sessions
import org.kernora.m3

Item {
    id: root
    height: screenGeometry.height
    width: screenGeometry.width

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

    property color backgroundColor: Qt.rgba(0, 0, 0, 0.6)
    property QtObject blur: null
    readonly property bool frosted: !M3.classic && blur !== null && blur.available

    Component.onCompleted: {
        menu.forceActiveFocus();
        if (M3.classic) {
            return;
        }
        try {
            blur = Qt.createQmlObject("import org.kernora.shell\nWindowBlur {}", root, "LogoutBlur");
            blur.rect = Qt.binding(() => Qt.rect(0, 0, root.width, root.height));
            blur.enabled = Qt.binding(() => root.shown > 0);
            blur.window = Qt.binding(() => root.Window.window);
        } catch (error) {
            blur = null;
        }
    }

    function ui(text: string): string {
        return i18nd("kernora-ui", text);
    }

    readonly property var actions: {
        const all = [];
        all.push({ icon: "kernora-power-lock", text: ui("Lock"), run: () => root.lockScreenRequested() });
        if (maysd) {
            if (softwareUpdatePending) {
                all.push({ icon: "system-shutdown-update", text: ui("Update and power off"), run: () => root.haltUpdateRequested() });
            }
            all.push({ icon: "kernora-power-off", text: ui("Power off"), run: () => root.haltRequested() });
            if (softwareUpdatePending) {
                all.push({ icon: "system-reboot-update", text: ui("Update and restart"), run: () => root.rebootUpdateRequested() });
            }
            all.push({ icon: "kernora-power-restart", text: ui("Restart"), run: () => root.rebootRequested() });
        }
        if (spdMethods.SuspendState) {
            all.push({ icon: "system-suspend", text: ui("Sleep"), run: () => root.suspendRequested(2) });
        }
        if (spdMethods.HibernateState) {
            all.push({ icon: "system-suspend-hibernate", text: ui("Hibernate"), run: () => root.suspendRequested(4) });
        }
        if (canLogout) {
            all.push({ icon: "kernora-power-sign-out", text: ui("Sign out"), run: () => root.logoutRequested() });
        }
        return all;
    }
    readonly property int startIndex: {
        const wanted = sdtype === ShutdownType.ShutdownTypeReboot ? "kernora-power-restart"
            : sdtype === ShutdownType.ShutdownTypeNone ? "kernora-power-sign-out" : "kernora-power-off";
        return Math.max(0, actions.findIndex(action => action.icon === wanted));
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

    Shape {
        anchors.fill: parent
        opacity: root.shown
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillColor: root.backgroundColor
            fillRule: ShapePath.OddEvenFill

            PathRectangle {
                width: root.width
                height: root.height
            }
            PathRectangle {
                x: card.x
                y: card.y
                width: root.frosted ? card.width : 0
                height: root.frosted ? card.height : 0
                radius: root.frosted ? card.radius : 0
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        onClicked: root.leave()
    }

    MPlateShadow {
        anchors.fill: card
        visible: !M3.classic
        radius: card.radius
        opacity: root.shown
    }
    Rectangle {
        id: card
        x: Math.round((parent.width - width) / 2) + Math.round(20 * (1 - root.entered) - 10 * root.gone)
        y: Math.round((parent.height - height) / 2)
        opacity: root.shown
        width: menu.implicitWidth
        height: menu.implicitHeight
        radius: M3.classic ? M3.cornerDialog : 28
        color: M3.classic ? M3.surfaceContainerLow : root.frosted ? MShade.panel : MShade.over(MShade.panel, MShade.solid)

        MouseArea {
            anchors.fill: parent
        }

        MPowerMenu {
            id: menu
            anchors.fill: parent
            focus: true
            actions: root.actions
            maxColumns: root.width >= 600 ? 3 : 2
            focusIndex: root.startIndex
            onDismissed: root.leave()
        }
    }
}
