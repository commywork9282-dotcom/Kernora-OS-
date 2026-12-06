// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-FileCopyrightText: 2024 The Android Open Source Project
// SPDX-License-Identifier: GPL-3.0-or-later AND Apache-2.0

import QtQuick
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWin
import org.kernora.m3

Window {
    id: root

    required property var client
    required property QtObject controller
    required property bool maximized
    required property bool maximizable
    required property bool resizable
    required property rect frame
    required property rect button

    property real progress: 0
    property real backgroundAlpha: 0
    property real controlsAlpha: 0
    property real lift: 0
    property bool closing: false
    property bool waiting: false
    property bool split: false
    property int snapSide: 0

    readonly property int room: 8
    readonly property int padding: 2
    readonly property int toggleWidth: 108
    readonly property int toggleHeight: 60
    readonly property int columnWidth: toggleWidth + 4 * 2
    readonly property int cardPadding: 12
    readonly property int cardWidth: cardPadding * 2 + columnWidth * (resizable ? 2 : 1)
    readonly property int cardHeight: 16 + toggleHeight + 4 + 16 + 16
    readonly property int pillHeight: 52
    readonly property int contentWidth: Math.max(cardWidth, 48 * 3)
    readonly property int menuWidth: contentWidth + padding * 2
    readonly property int menuHeight: padding + cardHeight + 2 + pillHeight + padding
    readonly property rect area: {
        const found = KWin.Workspace.clientArea(KWin.Workspace.FullScreenArea, root.client);
        return found && found.width > 0 ? found : Qt.rect(-100000, -100000, 200000, 200000);
    }
    readonly property int menuLeft: Math.max(area.x, Math.min(area.x + area.width - menuWidth,
                                                              Math.round(frame.x + button.x - (menuWidth - button.width) / 2)))
    readonly property int menuTop: Math.min(area.y + area.height - menuHeight, Math.round(frame.y + button.y + button.height))
    readonly property rect inputRect: Qt.rect(room, 0, menuWidth, menuHeight)

    readonly property real heightScale: 0.8 + 0.2 * progress
    readonly property real cardNow: (cardHeight - (menuHeight - cardHeight) * (1 - heightScale)) / (2 - heightScale)
    readonly property real topInset: 16 - (cardNow + menuHeight - cardHeight) * (1 - heightScale)
    readonly property real shadowAlpha: (M3.dark ? 0.42 : 0.24) * (0.5 + 0.5 * lift)
    readonly property font labelFont: Qt.font({ family: M3.typeface, pixelSize: 11, weight: 500 })

    function ms(value) {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function open() {
        root.split = root.client.tile !== null && root.client.tile !== undefined;
        root.waiting = true;
        root.show();
        mapGuard.restart();
    }

    function begin() {
        if (!root.waiting) {
            return;
        }
        root.waiting = false;
        mapGuard.stop();
        opening.restart();
    }

    function dismiss() {
        if (root.closing) {
            return;
        }
        root.closing = true;
        root.waiting = false;
        mapGuard.stop();
        opening.stop();
        closingMotion.restart();
    }

    function act(action) {
        root.dismiss();
        Qt.callLater(action);
    }

    function snappedTo(left) {
        const tile = root.client ? root.client.tile : null;
        if (!tile || root.maximized) {
            return false;
        }
        const bounds = tile.absoluteGeometry;
        const free = KWin.Workspace.clientArea(KWin.Workspace.MaximizeArea, root.client);
        if (!bounds || !free || bounds.width >= free.width - 2) {
            return false;
        }
        return left ? Math.abs(bounds.x - free.x) < 2 : Math.abs(bounds.x + bounds.width - free.x - free.width) < 2;
    }

    function snap(left) {
        root.act(() => {
            if (!root.client || root.snappedTo(left)) {
                return;
            }
            KWin.Workspace.activeWindow = root.client;
            if (left) {
                KWin.Workspace.slotWindowQuickTileLeft();
            } else {
                KWin.Workspace.slotWindowQuickTileRight();
            }
        });
    }

    function toggleSize() {
        root.act(() => {
            if (!root.maximized && root.split && root.client) {
                root.client.tile = null;
            }
            root.controller.setMaximized(!root.maximized);
        });
    }

    flags: Qt.Window | Qt.FramelessWindowHint | Qt.BypassWindowManagerHint | Qt.NoDropShadowWindowHint
    color: "transparent"
    x: menuLeft - room
    y: menuTop
    width: menuWidth + room * 2
    height: menuHeight + room

    onFrameSwapped: root.begin()
    onClosing: close => {
        close.accepted = false;
        root.dismiss();
    }

    Connections {
        target: root.client
        function onFrameGeometryChanged() {
            root.dismiss();
        }
        function onActiveChanged() {
            if (!root.client.active) {
                root.dismiss();
            }
        }
    }

    Timer {
        id: mapGuard
        interval: 400
        onTriggered: root.begin()
    }

    ParallelAnimation {
        id: opening
        NumberAnimation {
            target: root
            property: "progress"
            from: 0
            to: 1
            duration: root.ms(300)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.05, 0.7, 0.1, 1, 1, 1]
        }
        NumberAnimation {
            target: root
            property: "backgroundAlpha"
            from: 0
            to: 1
            duration: root.ms(50)
            easing.type: Easing.InOutSine
        }
        SequentialAnimation {
            PauseAnimation { duration: root.ms(33) }
            ParallelAnimation {
                NumberAnimation { target: root; property: "controlsAlpha"; from: 0; to: 1; duration: root.ms(50); easing.type: Easing.InOutSine }
                NumberAnimation { target: root; property: "lift"; from: 0; to: 1; duration: root.ms(50); easing.type: Easing.InOutSine }
            }
        }
    }

    ParallelAnimation {
        id: closingMotion
        NumberAnimation {
            target: root
            property: "progress"
            to: 0
            duration: root.ms(200)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
        }
        NumberAnimation { target: root; property: "controlsAlpha"; to: 0; duration: root.ms(50); easing.type: Easing.InOutSine }
        NumberAnimation { target: root; property: "lift"; to: 0; duration: root.ms(50); easing.type: Easing.InOutSine }
        SequentialAnimation {
            PauseAnimation { duration: root.ms(33) }
            NumberAnimation { target: root; property: "backgroundAlpha"; to: 0; duration: root.ms(50); easing.type: Easing.InOutSine }
        }
        onFinished: root.controller.finishLayout()
    }

    component Label: Text {
        width: root.toggleWidth
        height: 16
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font: root.labelFont
        color: M3.surfaceContent
        elide: Text.ElideRight
        transform: Scale {
            origin.y: 8
            yScale: 1 / root.heightScale
        }
    }

    Item {
        id: menu
        x: root.room
        width: root.menuWidth
        height: root.menuHeight

        HoverHandler {
            onHoveredChanged: root.controller.setLayoutHovered(hovered)
        }

        Item {
            id: card
            x: root.padding + (root.contentWidth - root.cardWidth) / 2
            y: root.padding
            width: root.cardWidth
            height: root.cardNow
            transform: [
                Scale {
                    origin.y: card.height / 2
                    yScale: root.heightScale
                },
                Translate {
                    y: (root.heightScale - 1) * root.cardHeight
                }
            ]

            Kirigami.ShadowedRectangle {
                anchors.fill: parent
                radius: 16
                color: M3.surfaceContainerLow
                opacity: root.backgroundAlpha
                shadow.size: 8
                shadow.yOffset: 2
                shadow.color: Qt.rgba(0, 0, 0, root.shadowAlpha)
            }

            Item {
                anchors.fill: parent
                clip: true
                opacity: root.controlsAlpha

                Item {
                    id: sizeToggle
                    readonly property bool active: sizeArea.containsMouse || sizeArea.pressed
                    readonly property real fillX: root.maximized ? 15 : 4
                    readonly property real fillY: root.maximized ? 13 : 4
                    x: root.cardPadding + 4
                    y: root.topInset
                    width: root.toggleWidth
                    height: root.toggleHeight
                    transform: Scale {
                        origin.y: root.toggleHeight / 2
                        yScale: 1 / root.heightScale
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: 6
                        color: sizeToggle.active ? M3.primary : M3.withAlpha(M3.outlineVariant, 0.6)
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        radius: 6
                        color: M3.surfaceContainerLow
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        radius: 6
                        visible: sizeToggle.active
                        color: M3.withAlpha(M3.primary, 0.12)
                    }
                    Rectangle {
                        x: sizeToggle.fillX
                        y: sizeToggle.fillY
                        width: parent.width - sizeToggle.fillX * 2
                        height: parent.height - sizeToggle.fillY * 2
                        radius: 4
                        color: sizeToggle.active ? M3.primary : M3.outlineVariant
                    }
                    MouseArea {
                        id: sizeArea
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: root.maximizable
                        onClicked: root.toggleSize()
                    }
                }

                Label {
                    x: sizeToggle.x
                    y: root.topInset + root.toggleHeight + 4
                    text: root.maximized ? i18nd("kernora-ui", "Restore") : i18nd("kernora-ui", "Maximize")
                }

                Item {
                    id: snapLayout
                    readonly property bool active: root.snapSide !== 0
                    readonly property color inactiveSide: M3.outlineVariant
                    readonly property color semiActiveSide: M3.withAlpha(M3.primary, 0.4)
                    visible: root.resizable
                    x: root.cardPadding + root.columnWidth + 4
                    y: root.topInset
                    width: root.toggleWidth
                    height: root.toggleHeight
                    transform: Scale {
                        origin.y: root.toggleHeight / 2
                        yScale: 1 / root.heightScale
                    }

                    function sideColour(side) {
                        if (root.snapSide === side) {
                            return M3.primary;
                        }
                        if (root.snapSide !== 0) {
                            return snapLayout.semiActiveSide;
                        }
                        return snapArea.pressed && snapArea.pressedSide === side ? M3.primary : snapLayout.inactiveSide;
                    }

                    function sideAt(x, y) {
                        if (y < 4 || y > 4 + 52) {
                            return 0;
                        }
                        if (x >= 4 && x <= 4 + 48) {
                            return -1;
                        }
                        if (x >= 56 && x <= 56 + 48) {
                            return 1;
                        }
                        return 0;
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: 6
                        color: snapLayout.active ? M3.withAlpha(M3.primary, 0.12) : M3.surfaceContainerLow
                        border.width: 1
                        border.color: snapLayout.active ? M3.primary : M3.withAlpha(M3.outlineVariant, 0.6)
                    }
                    Rectangle {
                        x: 4
                        y: 4
                        width: 48
                        height: 52
                        radius: 4
                        color: snapLayout.sideColour(-1)
                    }
                    Rectangle {
                        x: 56
                        y: 4
                        width: 48
                        height: 52
                        radius: 4
                        color: snapLayout.sideColour(1)
                    }
                    MouseArea {
                        id: snapArea
                        property int pressedSide: 0
                        anchors.fill: parent
                        hoverEnabled: true
                        onPositionChanged: mouse => root.snapSide = mouse.x < width / 2 ? -1 : 1
                        onContainsMouseChanged: {
                            if (!containsMouse) {
                                root.snapSide = 0;
                            }
                        }
                        onPressed: mouse => pressedSide = snapLayout.sideAt(mouse.x, mouse.y)
                        onClicked: mouse => {
                            const side = snapLayout.sideAt(mouse.x, mouse.y);
                            if (side !== 0 && side === pressedSide) {
                                root.snap(side < 0);
                            }
                        }
                    }
                }

                Label {
                    visible: root.resizable
                    x: snapLayout.x
                    y: root.topInset + root.toggleHeight + 4
                    text: i18nd("kernora-ui", "Resize")
                }
            }
        }

        Item {
            id: pill
            x: root.padding
            y: root.padding + root.cardNow + 2
            width: root.contentWidth
            height: root.pillHeight
            transform: [
                Scale {
                    origin.y: root.pillHeight / 2
                    yScale: root.heightScale
                },
                Translate {
                    y: (root.heightScale - 1) * root.pillHeight
                }
            ]

            Kirigami.ShadowedRectangle {
                anchors.fill: parent
                radius: 26
                color: M3.surfaceContainerLow
                opacity: root.backgroundAlpha
                shadow.size: 8
                shadow.yOffset: 2
                shadow.color: Qt.rgba(0, 0, 0, root.shadowAlpha)
            }

            Item {
                anchors.fill: parent
                clip: true

                WindowingPill {
                    anchors.fill: parent
                    opacity: root.controlsAlpha
                    client: root.client
                    controller: root.controller
                    maximized: root.maximized
                    maximizable: root.maximizable
                    split: root.split
                    transform: Scale {
                        origin.y: root.pillHeight / 2
                        yScale: 1 / root.heightScale
                    }
                    onActivated: action => root.act(action)
                }
            }
        }
    }
}
