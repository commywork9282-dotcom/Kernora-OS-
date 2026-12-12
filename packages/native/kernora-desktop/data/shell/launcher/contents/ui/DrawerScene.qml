/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import org.kernora.bartint
import "m3"

FocusScope {
    id: scene

    property QtObject launcher: null
    property var appsModel: null
    property string screenName
    property bool windowShown: false
    property real reveal: 0
    property real areaWidth: width
    property real areaHeight: height

    readonly property bool pixel: !M3.classic
    readonly property real scrimOpacity: pixel ? (M3.dark ? 0.64 : 0.32) : M3.dark ? 0.55 : 0
    property QtObject blur: null
    readonly property bool frosted: blur !== null && blur.available

    signal requestClose()
    signal leftScreen()
    signal dragStarted()
    signal dragFinished()

    Component.onCompleted: {
        try {
            blur = Qt.createQmlObject("import org.kernora.shell\nWindowBlur { radius: 28 }", scene, "DrawerBlur");
        } catch (error) {
            blur = null;
        }
        if (blur) {
            blur.window = Qt.binding(() => scene.Window.window);
            blur.radius = Qt.binding(() => scene.pixel ? 0 : 28);
            blur.rect = Qt.binding(() => scene.pixel ? Qt.rect(0, 0, scene.width, scene.height)
                                                     : Qt.rect(sheet.x, sheet.y, sheet.width, sheet.height));
            blur.enabled = Qt.binding(() => scene.windowShown && scene.reveal > 0.02 && scene.width > 1);
        }
    }

    function enter(byKey: bool): void {
        leaving.stop();
        sheet.prepare(byKey);
        entering.from = reveal;
        entering.restart();
    }

    function leave(): void {
        entering.stop();
        leaving.from = reveal;
        leaving.restart();
    }

    function finish(): void {
        entering.stop();
        leaving.stop();
        reveal = 0;
        sheet.dropDrag();
    }

    Binding {
        target: LauncherState
        property: "screen"
        value: scene.screenName
        when: scene.windowShown
    }
    Binding {
        target: LauncherState
        property: "scrim"
        value: scene.scrimOpacity * scene.reveal
        when: scene.windowShown
    }

    NumberAnimation {
        id: entering
        target: scene
        property: "reveal"
        to: 1
        duration: scene.pixel ? 300 : M3.durationMedium4
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingEmphasizedDecelerate
    }
    NumberAnimation {
        id: leaving
        target: scene
        property: "reveal"
        to: 0
        duration: scene.pixel ? 250 : M3.durationShort4
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingEmphasizedAccelerate
        onFinished: scene.leftScreen()
    }

    Keys.onEscapePressed: scene.requestClose()

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: scene.scrimOpacity * scene.reveal
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: scene.requestClose()
        onWheel: wheel => wheel.accepted = true
    }

    DrawerSheet {
        id: sheet

        height: scene.pixel ? Math.min(664, Math.round(scene.Screen.height * 0.8), scene.areaHeight) : Math.min(760, Math.round(scene.areaHeight * 0.8))
        width: scene.pixel ? Math.min(scene.areaWidth, 848) : Math.min(scene.areaWidth - 32, Math.round(height / 1.19))
        x: Math.round((scene.areaWidth - width) / 2)
        y: scene.pixel ? scene.areaHeight - height + Math.round((1 - scene.reveal) * height)
                       : scene.areaHeight - height - 12 + Math.round((1 - scene.reveal) * 56)
        opacity: scene.pixel ? 1 : Math.min(1, scene.reveal * 1.6)
        focus: true

        launcher: scene.launcher
        appsModel: scene.appsModel
        reveal: scene.reveal
        frosted: scene.frosted

        onRequestClose: scene.requestClose()
        onDragStarted: {
            entering.stop();
            leaving.stop();
            scene.reveal = 0;
            scene.dragStarted();
        }
        onDragFinished: scene.dragFinished()
    }
}
