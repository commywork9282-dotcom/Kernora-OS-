/*
    SPDX-FileCopyrightText: 2021-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kernora.m3

Item {
    id: spring

    property Item page: null
    property Item stage: null
    property color accent: "white"
    property color hoverFill: "white"
    property color hoverInk: "black"
    property color surface: "white"
    property color scrimColor: "black"

    property bool engaged: false
    property bool armed: false
    property bool barShown: false
    property bool flying: false
    readonly property bool holding: armed || flying

    property string url: ""
    property string label: ""
    property string symbol: "window-close"
    property string message: ""
    property var iconSource: ""
    property point grab: Qt.point(0, 0)
    property size iconSize: Qt.size(0, 0)

    signal removed(string url, string message)

    readonly property real side: Math.min(Screen.width, Screen.height)
    readonly property bool landscape: Screen.width >= Screen.height
    readonly property bool wide: side >= 720
    readonly property bool tablet: side >= 600
    readonly property real barSize: wide ? 72 : 56
    readonly property real barTop: !tablet ? 32 : landscape ? 0 : wide ? 110 : 64
    readonly property real barBottom: wide ? (landscape ? 32 : 48) : 16
    readonly property real hotseatGap: !tablet ? 76 : wide ? (landscape ? 64 : 108) : (landscape ? 44 : 65)
    readonly property real textSize: wide ? 20 : 16
    readonly property real padX: wide ? 24 : 16
    readonly property real padY: tablet && !wide ? 16 : 8
    readonly property real dragPadding: 14
    readonly property real nextPageVisible: 48

    readonly property real shrunkTop: barTop + barSize + barBottom
    readonly property real shrunkBottom: height - hotseatGap
    readonly property real springScale: {
        if (width <= 0 || height <= 0) {
            return 1;
        }
        let scale = Math.min(1, (shrunkBottom - shrunkTop) / height);
        const scaled = width * scale;
        const room = width - 2 * nextPageVisible;
        if (scaled > room) {
            scale *= room / scaled;
        }
        return Math.max(0.1, scale);
    }
    readonly property real springShift: shrunkTop - height * (1 - springScale) / 2

    property real clock: 1
    property real goal: 0
    property real zoomFrom: 0
    property real linearFrom: 0
    readonly property real zoom: zoomFrom + (goal - zoomFrom) * zoomOut(clock)
    readonly property real linear: linearFrom + (goal - linearFrom) * clock
    readonly property real pageScale: 1 + (springScale - 1) * zoom
    readonly property real pageShift: springShift * zoom

    property var outlines: [null, null, null, null]
    property var outlineOn: [false, false, false, false]
    property int outlineCurrent: 0

    function zoomOut(value: real): real {
        return (1 - 0.35 / (0.35 + value)) / (1 - 0.35 / 1.35);
    }

    function motionMs(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function moveTo(value: real): void {
        if (spring.goal === value && (springClock.running || spring.clock >= 1)) {
            return;
        }
        const zoomNow = spring.zoom;
        const linearNow = spring.linear;
        springClock.stop();
        spring.clock = 0;
        spring.zoomFrom = zoomNow;
        spring.linearFrom = linearNow;
        spring.goal = value;
        springClock.duration = spring.motionMs(150);
        springClock.restart();
    }

    onEngagedChanged: spring.moveTo(spring.engaged ? 1 : 0)

    function begin(url: string, label: string, symbol: string, message: string,
                   source: var, iconRect: rect, cursor: point): void {
        exitDelay.stop();
        fly.stop();
        flyer.visible = false;
        spring.flying = false;
        spring.url = url;
        spring.label = label;
        spring.symbol = symbol;
        spring.message = message;
        spring.iconSource = source;
        spring.iconSize = Qt.size(iconRect.width, iconRect.height);
        spring.grab = Qt.point(iconRect.x - cursor.x, iconRect.y - cursor.y);
        spring.armed = true;
        spring.barShown = true;
        spring.engaged = true;
    }

    function finish(): void {
        spring.armed = false;
        spring.mark(null);
        if (spring.flying) {
            return;
        }
        spring.barShown = false;
        exitDelay.interval = 500;
        exitDelay.restart();
    }

    function launch(point: point): void {
        const view = spring.iconSize;
        const icon = symbolItem.mapToItem(spring, 0, 0, symbolItem.width, symbolItem.height);
        flyer.width = view.width;
        flyer.height = view.height;
        flyer.x = point.x + spring.grab.x;
        flyer.y = point.y + spring.grab.y;
        flyer.scale = 1;
        flyer.opacity = 0.65;
        flyer.visible = true;
        flyX.to = icon.x + icon.width / 2 - view.width / 2;
        flyY.to = icon.y + icon.height / 2 - view.height / 2;
        flyAlpha.to = view.width > 0 ? Math.min(1, icon.width / view.width) : 0;
        const duration = spring.motionMs(285);
        flyX.duration = duration;
        flyY.duration = duration;
        flyScale.duration = duration;
        flyAlpha.duration = duration;
        spring.flying = true;
        fly.restart();
    }

    function mark(rect: var): void {
        const outlines = spring.outlines.slice();
        const on = spring.outlineOn.slice();
        const current = spring.outlines[spring.outlineCurrent];
        if (rect && current && spring.outlineOn[spring.outlineCurrent] && current.x === rect.x && current.y === rect.y
                && current.width === rect.width && current.height === rect.height) {
            return;
        }
        on[spring.outlineCurrent] = false;
        if (rect) {
            const next = (spring.outlineCurrent + 1) % outlines.length;
            outlines[next] = rect;
            on[next] = true;
            spring.outlineCurrent = next;
        }
        spring.outlines = outlines;
        spring.outlineOn = on;
    }

    NumberAnimation {
        id: springClock
        target: spring
        property: "clock"
        from: 0
        to: 1
        easing.type: Easing.Linear
    }

    Timer {
        id: exitDelay
        onTriggered: spring.engaged = false
    }

    Rectangle {
        parent: spring.stage
        anchors.fill: parent
        z: -1
        visible: opacity > 0
        color: spring.scrimColor
        opacity: 0.2 * Math.max(0, spring.linear)
    }

    Rectangle {
        parent: spring.page
        anchors.fill: parent
        z: -2
        visible: opacity > 0
        opacity: Math.max(0, Math.min(1, spring.zoom))
        radius: 28
        color: Qt.alpha(spring.surface, 0.35)
        border.width: 2
        border.color: spring.accent
        antialiasing: true
    }

    Item {
        parent: spring.page
        anchors.fill: parent
        z: -1

        Repeater {
            model: 4

            delegate: Rectangle {
                id: outline

                required property int index
                readonly property var cell: spring.outlines[index]
                readonly property bool lit: spring.outlineOn[index]
                readonly property real insetX: cell ? Math.max(0, Math.min((cell.width - spring.iconSize.width) / 2, 6)) : 0
                readonly property real insetY: cell ? Math.max(0, Math.min((cell.height - spring.iconSize.height) / 2, 6)) : 0

                visible: cell !== null && opacity > 0
                x: cell ? cell.x + insetX : 0
                y: cell ? cell.y + insetY : 0
                width: cell ? cell.width - 2 * insetX : 0
                height: cell ? cell.height - 2 * insetY : 0
                radius: 16
                color: "transparent"
                border.width: 3
                border.color: spring.accent
                antialiasing: true
                opacity: 0

                onLitChanged: {
                    fade.to = outline.lit ? 1 : 0;
                    fade.restart();
                }

                NumberAnimation {
                    id: fade
                    target: outline
                    property: "opacity"
                    duration: spring.motionMs(500)
                    easing.type: Easing.OutQuint
                }
            }
        }
    }

    Item {
        id: bar

        x: 0
        y: spring.barTop
        width: spring.width
        height: spring.barSize
        visible: opacity > 0
        opacity: spring.barShown ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: spring.motionMs(175)
                easing.type: Easing.InQuad
            }
        }

        Rectangle {
            id: button

            readonly property bool hot: target.containsDrag || spring.flying
            readonly property color ink: hot ? spring.hoverInk : spring.accent

            width: Math.min(bar.width, content.width + 2 * spring.padX)
            height: bar.height
            x: Math.round((bar.width - width) / 2)
            radius: Math.min(80, height / 2)
            color: hot ? spring.hoverFill : "transparent"
            border.width: hot ? 0 : 2
            border.color: spring.accent
            antialiasing: true

            Row {
                id: content

                anchors.centerIn: parent
                spacing: 8

                Kirigami.Icon {
                    id: symbolItem
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20
                    height: 20
                    source: spring.symbol
                    isMask: true
                    roundToIconSize: false
                    color: button.ink
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Math.max(0, bar.width - 2 * spring.padX - symbolItem.width - content.spacing))
                    text: spring.label
                    color: button.ink
                    font.family: M3.titleMedium.family
                    font.weight: M3.titleMedium.weight
                    font.pixelSize: spring.textSize
                    maximumLineCount: 1
                    elide: Text.ElideRight
                    renderType: Text.NativeRendering
                }
            }
        }

        DropArea {
            id: target

            x: button.x
            y: button.y
            width: button.width
            height: button.height + spring.dragPadding
            enabled: spring.armed

            onEntered: drag => {
                drag.accepted = spring.armed;
            }
            onDropped: drop => {
                drop.accept(Qt.CopyAction);
                spring.launch(target.mapToItem(spring, drop.x, drop.y));
            }
        }
    }

    Kirigami.Icon {
        id: flyer

        visible: false
        source: spring.iconSource
        roundToIconSize: false
        animated: false
    }

    ParallelAnimation {
        id: fly

        NumberAnimation {
            id: flyX
            target: flyer
            property: "x"
            easing.type: Easing.OutQuart
        }
        NumberAnimation {
            id: flyY
            target: flyer
            property: "y"
            easing.type: Easing.OutQuart
        }
        NumberAnimation {
            id: flyScale
            target: flyer
            property: "scale"
            to: 0.1
            easing.type: Easing.OutQuart
        }
        NumberAnimation {
            id: flyAlpha
            target: flyer
            property: "opacity"
            easing.type: Easing.OutQuart
        }

        onFinished: {
            flyer.visible = false;
            const url = spring.url;
            const message = spring.message;
            spring.flying = false;
            spring.removed(url, message);
            spring.barShown = false;
            spring.engaged = false;
        }
    }
}
