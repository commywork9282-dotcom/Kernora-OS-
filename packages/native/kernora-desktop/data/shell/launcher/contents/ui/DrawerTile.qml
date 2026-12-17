/*
    SPDX-FileCopyrightText: 2016 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import org.kde.kirigami as Kirigami
import "m3"

Item {
    id: root

    property string name
    property var iconSource
    property url url
    property bool current: false
    property bool labelShown: true
    property bool spotlight: false
    property Item dots: null
    property bool dotSuppressed: false
    property bool launching: false
    property string dotShape: dots ? dots.shape : "circle"
    readonly property string dotEntry: dots ? dots.entryOf(url.toString()) : ""
    readonly property Item iconItem: icon
    readonly property bool pixel: !M3.classic
    readonly property bool held: mouse.held
    readonly property bool draggable: url.toString().startsWith("file:")
    readonly property real liftScale: (icon.width + 6) / icon.width

    signal clicked()

    function markLaunching(): void {
        if (M3.motionScale > 0) {
            launching = true;
            launchReset.restart();
        }
    }
    signal menuRequested(real x, real y, bool held)
    signal dragStarted()
    signal dragFinished(bool dropped)

    z: spotlight ? 1 : 0
    scale: spotlight ? 1.15 : 1

    Behavior on scale {
        NumberAnimation {
            duration: root.ms(root.spotlight ? 225 : 275)
            easing.type: Easing.InOutSine
        }
    }

    Accessible.role: Accessible.Button
    Accessible.name: dots ? dots.label(dotEntry, name) : name

    function ms(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function animateIcon(to: real, duration: int, curve: int): void {
        iconScale.stop();
        iconScale.to = to;
        iconScale.duration = ms(duration);
        iconScale.easing.type = curve;
        iconScale.start();
    }

    function resetPointer(): void {
        hold.stop();
        mouse.held = false;
        mouse.dragging = false;
        icon.shift = Qt.point(0, 0);
    }

    function startDrag(px: real, py: real): void {
        mouse.dragging = true;
        const size = Math.round(icon.width * liftScale);
        const k = size / icon.width;
        const spot = Qt.point(Math.round((px - icon.x) * k), Math.round((py - icon.y) * k));
        icon.grabToImage(result => {
            if (!mouse.dragging) {
                return;
            }
            root.Drag.imageSource = result.url;
            root.Drag.hotSpot = spot;
            root.dragStarted();
            root.Drag.active = true;
        }, Qt.size(size, size));
    }

    Drag.dragType: Drag.Automatic
    Drag.supportedActions: Qt.CopyAction | Qt.LinkAction
    Drag.proposedAction: Qt.CopyAction
    Drag.mimeData: ({ "text/uri-list": root.url.toString() })
    Drag.onDragFinished: dropAction => {
        root.Drag.active = false;
        iconScale.stop();
        icon.scale = 1;
        root.resetPointer();
        root.dragFinished(dropAction !== Qt.IgnoreAction);
    }

    Timer {
        id: hold
        interval: 300
        onTriggered: {
            if (!mouse.pressed || mouse.dragging) {
                return;
            }
            mouse.held = true;
            root.animateIcon(root.liftScale, 150, Easing.InOutSine);
            root.menuRequested(mouse.origin.x + mouse.anchors.margins, mouse.origin.y + mouse.anchors.margins, true);
        }
    }

    Rectangle {
        id: highlight
        anchors.fill: parent
        anchors.margins: 4
        radius: 20
        color: root.current ? M3.withAlpha(M3.surfaceContent, 0.12) : "transparent"

        MStateLayer {
            radius: highlight.radius
            color: M3.surfaceContent
            hovered: mouse.containsMouse && !mouse.held
            pressed: mouse.pressed && !mouse.held
            pressPoint: Qt.point(mouse.mouseX - highlight.x, mouse.mouseY - highlight.y)
        }
    }

    Kirigami.Icon {
        id: icon

        property point shift: Qt.point(0, 0)

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: shift.x
        y: (root.pixel ? 12 : 10) + shift.y
        z: 1
        width: root.pixel ? 60 : 44
        height: root.pixel ? 60 : 44
        source: root.iconSource
        animated: false
        roundToIconSize: false
        opacity: mouse.dragging && root.Drag.active ? 0 : 1

        NumberAnimation {
            id: iconScale
            target: icon
            property: "scale"
        }
    }

    MNotificationDot {
        x: Math.round((root.width - width) / 2)
        y: 10
        z: 2
        width: icon.width
        height: icon.height
        shape: root.dotShape
        dotted: !!root.dots && root.dots.has(root.dotEntry)
        suppressed: root.dotSuppressed || root.launching || (mouse.held && mouse.pressed) || mouse.dragging
    }

    Timer {
        id: launchReset
        interval: Math.max(1, Math.round(500 * M3.motionScale))
        onTriggered: root.launching = false
    }

    FontMetrics {
        id: metrics
        font.family: M3.bodySmall.family
        font.pixelSize: label.baseSize
    }

    Text {
        id: label

        readonly property int baseSize: Math.round((root.pixel ? 14 : 12) * M3.scale)
        readonly property int minSize: Math.round(10 * M3.scale)
        readonly property real widestWord: metrics.font.pixelSize > 0
            ? Math.max(1, ...root.name.split(/\s+/).map(word => metrics.advanceWidth(word))) : 1
        readonly property int fitSize: Math.floor(baseSize * width / widestWord)

        y: root.pixel ? 12 + icon.height + 14 : 10 + icon.height + 6
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 2
        anchors.rightMargin: 2
        text: root.name
        color: M3.surfaceContent
        font.family: M3.bodySmall.family
        font.pixelSize: root.pixel ? baseSize : Math.max(minSize, Math.min(baseSize, fitSize))
        font.weight: Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignTop
        wrapMode: root.pixel ? Text.NoWrap : fitSize < minSize ? Text.Wrap : Text.WordWrap
        maximumLineCount: root.pixel ? 1 : 2
        elide: Text.ElideRight
        lineHeight: 1.1
        renderType: Text.QtRendering

        NumberAnimation {
            id: labelFade
            target: label
            property: "opacity"
            to: 1
            duration: root.ms(233)
        }
    }

    onLabelShownChanged: {
        labelFade.stop();
        if (labelShown) {
            labelFade.start();
        } else {
            label.opacity = 0;
        }
    }

    MouseArea {
        id: mouse

        property bool held: false
        property bool dragging: false
        property point origin: Qt.point(0, 0)

        anchors.fill: parent
        anchors.margins: 4
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: held

        onPressed: event => {
            if (event.button !== Qt.LeftButton) {
                return;
            }
            root.resetPointer();
            origin = Qt.point(event.x, event.y);
            hold.restart();
            root.animateIcon(1.1, 200, Easing.InQuad);
        }
        onPositionChanged: event => {
            if (!pressed || !(pressedButtons & Qt.LeftButton)) {
                return;
            }
            const dx = event.x - origin.x;
            const dy = event.y - origin.y;
            if (!held) {
                const slop = 8;
                if (event.x < -slop || event.y < -slop || event.x > width + slop || event.y > height + slop) {
                    hold.stop();
                }
                return;
            }
            if (dragging) {
                return;
            }
            icon.shift = Qt.point(dx, dy);
            if (root.draggable && Math.hypot(dx, dy) > 16) {
                root.startDrag(event.x + anchors.margins, event.y + anchors.margins);
            }
        }
        onReleased: event => {
            if (event.button !== Qt.LeftButton) {
                return;
            }
            hold.stop();
            if (!dragging) {
                icon.shift = Qt.point(0, 0);
                root.animateIcon(1, 200, Easing.OutQuad);
            }
        }
        onCanceled: {
            const wasDragging = dragging;
            hold.stop();
            held = false;
            if (!wasDragging) {
                root.resetPointer();
                root.animateIcon(1, 200, Easing.OutQuad);
            }
        }
        onClicked: event => {
            if (event.button === Qt.RightButton) {
                root.menuRequested(event.x + anchors.margins, event.y + anchors.margins, false);
            } else if (!held && !dragging) {
                root.clicked();
            }
        }
    }
}
