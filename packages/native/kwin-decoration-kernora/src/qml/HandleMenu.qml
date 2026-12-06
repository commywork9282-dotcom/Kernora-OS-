// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-FileCopyrightText: 2024 The Android Open Source Project
// SPDX-License-Identifier: GPL-3.0-or-later AND Apache-2.0

import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWin
import org.kernora.m3

Window {
    id: root

    required property var client
    required property QtObject controller
    required property string appName
    required property color headerInk
    required property bool nameInHeader
    required property bool newWindow
    required property bool maximized
    required property bool maximizable
    required property rect frame

    property real progress: 0
    property bool closing: false
    property bool waiting: false
    property bool split: false
    property var siblings: []

    readonly property int room: 24
    readonly property real startScale: 24 / 32
    readonly property real menuScale: (1 - startScale) * progress + startScale
    readonly property real swap: 0.1
    readonly property real pillsAlpha: Math.min(1, Math.max(0, (progress - 1 / 3) * 2))
    readonly property real itemsAlpha: Math.min(1, Math.max(0, (progress - 2 / 3) * 3))
    readonly property color pillColour: M3.surfaceBright
    readonly property color ink: M3.surfaceContent
    readonly property bool manageWindows: newWindow && siblings.length >= 2
    readonly property font labelFont: Qt.font({ family: M3.typeface, pixelSize: 14, weight: 500 })

    readonly property string fullscreenPath: "M3.333,15H16.667V5H3.333V15ZM18.333,15C18.333,15.917 17.583,16.667 16.667,16.667H3.333C2.417,16.667 1.667,15.917 1.667,15V5C1.667,4.083 2.417,3.333 3.333,3.333H16.667C17.583,3.333 18.333,4.083 18.333,5V15ZM5,6.667H15V13.333H5V6.667Z"
    readonly property string splitPath: "M17.333,15H4V5H17.333V15ZM17.333,16.667C18.25,16.667 19,15.917 19,15V5C19,4.083 18.25,3.333 17.333,3.333H4C3.083,3.333 2.333,4.083 2.333,5V15C2.333,15.917 3.083,16.667 4,16.667H17.333ZM9.833,6.667H5.667V13.333H9.833V6.667ZM11.5,6.667H15.667V13.333H11.5V6.667Z"
    readonly property string desktopPath: "M16.667,15H3.333V5H16.667V15ZM16.667,16.667C17.583,16.667 18.333,15.917 18.333,15V5C18.333,4.083 17.583,3.333 16.667,3.333H3.333C2.417,3.333 1.667,4.083 1.667,5V15C1.667,15.917 2.417,16.667 3.333,16.667H16.667ZM15,6.667H9.167V8.333H13.333V10H15V6.667ZM5,9.167H12.5V13.333H5V9.167Z"
    readonly property string newWindowPath: "M15 16V14H13V12.5H15V10.5H16.5V12.5H18.5V14H16.5V16H15ZM3.5 17C3.09722 17 2.74306 16.8542 2.4375 16.5625C2.14583 16.2569 2 15.9028 2 15.5V4.5C2 4.08333 2.14583 3.72917 2.4375 3.4375C2.74306 3.14583 3.09722 3 3.5 3H14.5C14.9167 3 15.2708 3.14583 15.5625 3.4375C15.8542 3.72917 16 4.08333 16 4.5V9H14.5V7H3.5V15.5H13.625V17H3.5ZM3.5 5.5H14.5V4.5H3.5V5.5ZM3.5 5.5V4.5V5.5Z"
    readonly property string manageWindowsPath: "M160,880Q127,880 103.5,856.5Q80,833 80,800L80,440Q80,407 103.5,383.5Q127,360 160,360L240,360L240,160Q240,127 263.5,103.5Q287,80 320,80L800,80Q833,80 856.5,103.5Q880,127 880,160L880,520Q880,553 856.5,576.5Q833,600 800,600L720,600L720,800Q720,833 696.5,856.5Q673,880 640,880L160,880ZM160,800L640,800Q640,800 640,800Q640,800 640,800L640,520L160,520L160,800Q160,800 160,800Q160,800 160,800ZM720,520L800,520Q800,520 800,520Q800,520 800,520L800,240L320,240L320,360L640,360Q673,360 696.5,383.5Q720,407 720,440L720,520Z"
    readonly property string collapsePath: "M 8 11.375 L 2 5.375 L 3.4 3.975 L 8 8.575 L 12.6 3.975 L 14 5.375 L 8 11.375 Z"

    function mix(from, to, t) {
        const lin = v => Math.pow(v, 2.2);
        const out = v => Math.pow(Math.max(0, v), 1 / 2.2);
        return Qt.rgba(out(lin(from.r) + t * (lin(to.r) - lin(from.r))),
                       out(lin(from.g) + t * (lin(to.g) - lin(from.g))),
                       out(lin(from.b) + t * (lin(to.b) - lin(from.b))),
                       from.a + t * (to.a - from.a));
    }

    function sameApp(other) {
        if (!other || !other.normalWindow || other.skipTaskbar || other.deleted) {
            return false;
        }
        if (root.client.desktopFileName.length > 0) {
            return other.desktopFileName === root.client.desktopFileName;
        }
        return other.resourceClass === root.client.resourceClass;
    }

    function open() {
        root.split = root.client.tile !== null && root.client.tile !== undefined;
        const order = KWin.Workspace.stackingOrder;
        const found = [];
        for (let i = order.length - 1; i >= 0; --i) {
            if (sameApp(order[i])) {
                found.push(order[i]);
            }
        }
        root.siblings = found;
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
        motion.stop();
        motion.from = 0;
        motion.to = 1;
        motion.start();
    }

    function dismiss() {
        if (root.closing) {
            return;
        }
        root.closing = true;
        root.waiting = false;
        mapGuard.stop();
        motion.stop();
        motion.from = root.progress;
        motion.to = 0;
        motion.start();
    }

    function act(action) {
        root.dismiss();
        Qt.callLater(action);
    }

    flags: Qt.Popup | Qt.FramelessWindowHint | Qt.NoDropShadowWindowHint
    color: "transparent"
    x: Math.round(frame.x) - room
    y: Math.round(frame.y) + 4 - room
    width: menu.width + room * 2
    height: menu.height + room * 2

    onProgressChanged: root.controller.setProgress(root.progress)
    onFrameSwapped: root.begin()
    onClosing: close => {
        close.accepted = false;
        root.dismiss();
    }

    Timer {
        id: mapGuard
        interval: 400
        onTriggered: root.begin()
    }

    NumberAnimation {
        id: motion
        target: root
        property: "progress"
        duration: Math.max(1, Math.round(600 * M3.motionScale))
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.05, 0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1, 1, 1]
        onFinished: {
            if (root.closing) {
                root.controller.finish();
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: root.dismiss()
    }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: root.dismiss()
    }

    component Pill: Kirigami.ShadowedRectangle {
        property real lift: 1
        x: 7
        width: 218
        radius: 26
        color: root.pillColour
        shadow.size: 8
        shadow.yOffset: 2
        shadow.color: Qt.rgba(0, 0, 0, (M3.dark ? 0.42 : 0.24) * lift)
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }
    }

    component Glyph: Shape {
        id: glyph
        property string path
        property real viewWidth: 20
        property real viewHeight: 20
        property color tint
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: glyph.tint
            strokeColor: "transparent"
            fillRule: ShapePath.OddEvenFill
            scale: Qt.size(glyph.width / glyph.viewWidth, glyph.height / glyph.viewHeight)
            PathSvg { path: glyph.path }
        }
    }

    component WindowingButton: Item {
        id: button
        property string path
        property real viewWidth: 20
        property bool selected: false
        property real insetLeft: 2
        property real insetRight: 2
        signal activated
        width: 48
        height: 48
        y: 2
        Rectangle {
            x: button.insetLeft
            y: 2
            width: parent.width - button.insetLeft - button.insetRight
            height: parent.height - 4
            radius: 24
            color: M3.withAlpha(root.ink, area.containsMouse ? 0.11 : area.pressed ? 0.15 : 0)
        }
        Glyph {
            x: 14
            width: 20
            height: 20 * 20 / button.viewWidth
            anchors.verticalCenter: parent.verticalCenter
            path: button.path
            viewWidth: button.viewWidth
            tint: area.pressed ? root.ink : button.selected ? M3.primary : root.ink
        }
        MouseArea {
            id: area
            anchors.fill: parent
            enabled: button.enabled
            hoverEnabled: true
            onClicked: button.activated()
        }
    }

    component ActionButton: Item {
        id: action
        property string path
        property real viewSize: 20
        property string text
        property real topRadius: 0
        property real bottomRadius: 0
        signal activated
        width: 218
        height: 52
        Rectangle {
            anchors.fill: parent
            topLeftRadius: action.topRadius
            topRightRadius: action.topRadius
            bottomLeftRadius: action.bottomRadius
            bottomRightRadius: action.bottomRadius
            color: M3.withAlpha(root.ink, actionArea.pressed ? 0.15 : actionArea.containsMouse ? 0.11 : 0)
        }
        Glyph {
            x: 16
            width: 20
            height: 20
            anchors.verticalCenter: parent.verticalCenter
            path: action.path
            viewWidth: action.viewSize
            viewHeight: action.viewSize
            tint: root.ink
        }
        Marquee {
            x: 52
            width: parent.width - 52 - 16
            anchors.verticalCenter: parent.verticalCenter
            text: action.text
            font: root.labelFont
            color: root.ink
            active: root.progress >= 1 && !root.closing
        }
        MouseArea {
            id: actionArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: action.activated()
        }
    }

    Item {
        id: menu
        x: root.room
        y: root.room
        width: 6 + 1 + 218 + 6
        height: (morePill.visible ? morePill.y + morePill.height : windowingPill.y + windowingPill.height) + 4
        transform: [
            Scale {
                origin.x: 6 / root.startScale
                origin.y: 0
                xScale: root.menuScale
                yScale: root.menuScale
            },
            Translate {
                x: 6 / 3 / root.startScale * (1 - root.progress)
                y: -4 / 2 * (1 - root.progress)
            }
        ]

        Pill {
            id: appPill
            y: 4
            height: 52
            color: M3.withAlpha(root.pillColour, root.progress)
            lift: root.progress

            Kirigami.Icon {
                x: 10
                y: 10
                width: 32
                height: 32
                source: root.client ? root.client.icon : ""
                opacity: root.progress < root.swap ? root.progress / root.swap : 1
            }

            Marquee {
                id: name
                x: 54
                width: 218 - 54 - 48
                height: 20
                anchors.verticalCenter: parent.verticalCenter
                text: root.appName
                font: root.labelFont
                color: root.mix(root.headerInk, root.ink, root.progress)
                active: root.progress >= 1 && !root.closing
                opacity: root.nameInHeader
                         ? (root.progress < root.swap ? root.progress / root.swap : 1)
                         : (root.progress > 0.2 ? (root.progress - 0.2) / 0.8 : 0)
                transform: [
                    Scale {
                        origin.x: name.width / 2
                        origin.y: name.height / 2
                        xScale: 1 / root.menuScale
                        yScale: 1 / root.menuScale
                    },
                    Translate {
                        x: 6 * 3 * (1 - root.progress)
                    }
                ]
            }

            Item {
                x: 218 - 48
                y: 2
                width: 48
                height: 48
                opacity: Math.max(0, (root.progress - root.swap) / (1 - root.swap))
                Rectangle {
                    x: 2
                    y: 2
                    width: 44
                    height: 44
                    radius: 22
                    color: M3.withAlpha(root.ink, collapseArea.pressed ? 0.15 : collapseArea.containsMouse ? 0.11 : 0)
                }
                Glyph {
                    x: 16
                    y: 16
                    width: 16
                    height: 16
                    viewWidth: 16
                    viewHeight: 16
                    rotation: 180
                    path: root.collapsePath
                    tint: root.ink
                }
                MouseArea {
                    id: collapseArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.dismiss()
                }
            }
        }

        Pill {
            id: windowingPill
            y: appPill.y + appPill.height + 2
            height: 52
            opacity: root.pillsAlpha
            lift: root.pillsAlpha

            Item {
                anchors.fill: parent
                opacity: root.itemsAlpha

                WindowingButton {
                    x: 18.5
                    insetLeft: 4
                    insetRight: 0
                    path: root.fullscreenPath
                    selected: root.maximized
                    enabled: !root.maximized && root.maximizable
                    onActivated: root.act(() => {
                        if (root.client && root.split) {
                            root.client.tile = null;
                        }
                        root.controller.setMaximized(true);
                    })
                }
                WindowingButton {
                    x: 85
                    path: root.splitPath
                    viewWidth: 21
                    selected: root.split && !root.maximized
                    enabled: !selected
                    onActivated: root.act(() => {
                        if (root.client) {
                            KWin.Workspace.activeWindow = root.client;
                            KWin.Workspace.slotWindowQuickTileRight();
                        }
                    })
                }
                WindowingButton {
                    x: 151.5
                    insetLeft: 0
                    insetRight: 4
                    path: root.desktopPath
                    selected: !root.split && !root.maximized
                    enabled: !selected
                    onActivated: root.act(() => {
                        if (root.maximized) {
                            root.controller.setMaximized(false);
                        } else if (root.client) {
                            root.client.tile = null;
                        }
                    })
                }
            }
        }

        Pill {
            id: morePill
            y: windowingPill.y + windowingPill.height + 2
            height: actions.height
            visible: root.newWindow || root.manageWindows
            opacity: root.pillsAlpha
            lift: root.pillsAlpha

            Column {
                id: actions
                opacity: root.itemsAlpha

                ActionButton {
                    visible: root.newWindow
                    path: root.newWindowPath
                    text: i18nd("kernora-ui", "New Window")
                    topRadius: 26
                    bottomRadius: root.manageWindows ? 0 : 26
                    onActivated: root.act(() => root.controller.openNewWindow())
                }
                ActionButton {
                    visible: root.manageWindows
                    path: root.manageWindowsPath
                    viewSize: 960
                    text: i18nd("kernora-ui", "Manage Windows")
                    topRadius: root.newWindow ? 0 : 26
                    bottomRadius: 26
                    onActivated: root.act(() => root.controller.manageWindows(root.siblings))
                }
            }
        }
    }
}
