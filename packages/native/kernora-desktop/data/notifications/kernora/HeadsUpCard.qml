/*
    SPDX-FileCopyrightText: 2014-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kde.kirigami as Kirigami
import org.kde.notificationmanager as NotificationManager

import org.kernora.m3

import "delegates" as Delegates
import "components" as Components

Item {
    id: slot

    property QtObject entry: null
    property Components.ModelInterface iface: null

    property real restY: 0
    property real startY: 0
    property real endY: 0
    property real endX: 0
    property real endRadius: M3.cornerCard
    property real endTop: M3.cornerCard
    property string mode: ""
    property bool pending: false
    property real t: 1

    property real dragY: 0

    readonly property bool busy: iface !== null
    readonly property bool leaving: mode === "disappear" || mode === "cycleOut" || mode === "flyAway" || docking
    readonly property bool docking: mode === "toShade" || mode === "docked"
    readonly property real dock: mode === "docked" ? 1 : mode === "toShade" ? eased : 0
    readonly property real cardHeight: Math.round((loader.item ? loader.item.implicitHeight : 0) + 32)
    readonly property bool hovered: hover.hovered || dismiss.hovered
    readonly property bool expanded: loader.item ? loader.item.effectiveExpanded : false
    readonly property bool menuOpen: loader.item ? loader.item.menuOpen : false
    readonly property bool interacting: touch.pressed || swipeSpring.running || flyAnim.running
    readonly property rect inputRect: Qt.rect(card.x, card.y + visTop, width, visHeight)

    signal tapped
    signal swipedAway
    signal swipedUp
    signal pulledDown
    signal finished
    signal menuRequested

    readonly property var fosi: [0.4, 0, 0.2, 1, 1, 1]
    readonly property var sofi: [0.8, 0, 0.6, 1, 1, 1]

    function bezier(c, x) {
        if (x <= 0) {
            return 0;
        }
        if (x >= 1) {
            return 1;
        }
        let lo = 0;
        let hi = 1;
        let u = x;
        for (let i = 0; i < 24; ++i) {
            const bx = 3 * (1 - u) * (1 - u) * u * c[0] + 3 * (1 - u) * u * u * c[2] + u * u * u;
            if (Math.abs(bx - x) < 0.0001) {
                break;
            }
            if (bx < x) {
                lo = u;
            } else {
                hi = u;
            }
            u = (lo + hi) / 2;
        }
        return 3 * (1 - u) * (1 - u) * u * c[1] + 3 * (1 - u) * u * u * c[3] + u * u * u;
    }

    readonly property real eased: bezier(fosi, t)
    readonly property real translateY: {
        switch (mode) {
        case "appear":
        case "cycleIn":
            return startY * (1 - eased);
        case "disappear":
        case "flyAway":
            return startY + (endY - startY) * bezier(sofi, t);
        case "cycleOut":
            return endY * t;
        case "toShade":
        case "docked":
            return startY + (endY - startY) * dock;
        }
        return 0;
    }
    readonly property real clipTop: mode === "cycleOut" ? eased : 0
    readonly property real clipBottom: {
        switch (mode) {
        case "appear":
        case "cycleIn":
            return eased;
        case "disappear":
        case "flyAway":
            return 1 - eased;
        }
        return 1;
    }
    readonly property real contentAlpha: {
        switch (mode) {
        case "appear":
        case "cycleIn":
            return bezier(fosi, (t - 0.55) / 0.45);
        case "disappear":
        case "flyAway":
        case "cycleOut":
            return 1 - bezier(fosi, t / 0.45);
        }
        return 1;
    }

    readonly property real visTop: Math.round(cardHeight * clipTop)
    readonly property real visHeight: Math.max(0, Math.round(cardHeight * (clipBottom - clipTop)))

    function present(newEntry, newMode, fromY) {
        flyAnim.stop();
        progress.stop();
        swipeSpring.jumpTo(0);
        dragY = 0;
        iface = null;
        entry = newEntry;
        iface = newEntry.modelInterface;
        startY = fromY;
        endY = 0;
        mode = newMode;
        t = 0;
        pending = true;
    }

    function leave(newMode, toY) {
        flyAnim.stop();
        progress.stop();
        startY = translateY + dragY;
        dragY = 0;
        endY = toY;
        mode = newMode;
        t = 0;
        pending = true;
    }

    function go() {
        if (!pending) {
            return;
        }
        pending = false;
        progress.restart();
    }

    function dockTo(dx, dy, radius) {
        flyAnim.stop();
        progress.stop();
        swipeSpring.jumpTo(0);
        startY = translateY + dragY;
        dragY = 0;
        endX = dx;
        endY = dy;
        endRadius = radius;
        endTop = M3.cornerCard;
        mode = "toShade";
        t = 0;
        pending = true;
    }

    function freeze(copy) {
        iface = copy;
    }

    function clear() {
        flyAnim.stop();
        progress.stop();
        swipeSpring.jumpTo(0);
        pending = false;
        mode = "";
        t = 1;
        dragY = 0;
        endX = 0;
        endRadius = M3.cornerCard;
        endTop = M3.cornerCard;
        entry = null;
        iface = null;
    }

    Components.ModelInterface {
        id: placeholder
    }

    NumberAnimation {
        id: progress
        target: slot
        property: "t"
        from: 0
        to: 1
        duration: Math.max(1, Math.round(400 * M3.motionScale))
        onFinished: {
            if (slot.leaving) {
                slot.finished();
            } else {
                slot.mode = "";
            }
        }
    }

    MSpring {
        id: swipeSpring
        dampingRatio: 0.95
        response: 0.2221
    }

    NumberAnimation {
        id: flyAnim
        target: swipeSpring
        property: "value"
        onFinished: slot.swipedAway()
    }

    Item {
        id: card
        x: swipeSpring.value + slot.endX * slot.dock
        y: slot.restY + slot.translateY + slot.dragY
        width: slot.width
        height: slot.cardHeight
        visible: slot.busy

        Kirigami.ShadowedRectangle {
            readonly property real bottomRadius: Math.min(M3.cornerCard + (slot.endRadius - M3.cornerCard) * slot.dock, slot.visHeight / 2)
            readonly property real topRadius: Math.min(M3.cornerCard + (slot.endTop - M3.cornerCard) * slot.dock, slot.visHeight / 2)
            y: slot.visTop
            width: parent.width
            height: slot.visHeight
            radius: Math.min(M3.cornerCard, height / 2)
            corners.topLeftRadius: topRadius
            corners.topRightRadius: topRadius
            corners.bottomLeftRadius: bottomRadius
            corners.bottomRightRadius: bottomRadius
            color: slot.iface && slot.iface.colorized ? slot.iface.colorizedFill : M3.classic ? M3.surfaceContainerHigh : M3.surfaceContainer
            shadow.size: 18
            shadow.yOffset: 4
            shadow.color: Qt.rgba(0, 0, 0, (M3.dark ? 0.42 : 0.2) * (1 - slot.dock))
        }

        Item {
            y: slot.visTop
            width: parent.width
            height: slot.visHeight
            clip: true

            MouseArea {
                id: touch
                width: card.width
                height: card.height
                y: -slot.visTop
                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                preventStealing: axis !== ""
                pressAndHoldInterval: 400
                cursorShape: slot.iface && slot.iface.hasDefaultAction ? Qt.PointingHandCursor : Qt.ArrowCursor

                property point origin
                property string axis: ""
                property bool detached: false
                property int detachDir: 0
                property var samples: []

                function scenePos(mouse) {
                    return touch.mapToItem(null, mouse.x, mouse.y);
                }

                function track(p) {
                    const stamp = Date.now();
                    samples.push({ t: stamp, x: p.x, y: p.y });
                    while (samples.length > 2 && stamp - samples[0].t > 100) {
                        samples.shift();
                    }
                }

                function velocity() {
                    const now = Date.now();
                    while (samples.length > 0 && now - samples[0].t > 100) {
                        samples.shift();
                    }
                    if (samples.length < 2 || now - samples[samples.length - 1].t > 40) {
                        return Qt.point(0, 0);
                    }
                    const a = samples[0];
                    const b = samples[samples.length - 1];
                    const dt = Math.max(1, b.t - a.t) / 1000;
                    return Qt.point((b.x - a.x) / dt, (b.y - a.y) / dt);
                }

                onPressed: mouse => {
                    if (mouse.button !== Qt.LeftButton || slot.leaving) {
                        return;
                    }
                    origin = scenePos(mouse);
                    axis = "";
                    detached = false;
                    detachDir = 0;
                    samples = [];
                    track(origin);
                }

                onPositionChanged: mouse => {
                    if (!(mouse.buttons & Qt.LeftButton) || slot.leaving) {
                        return;
                    }
                    const p = scenePos(mouse);
                    track(p);
                    const dx = p.x - origin.x;
                    const dy = p.y - origin.y;
                    if (axis === "") {
                        const slop = Qt.styleHints.startDragDistance;
                        if (Math.abs(dx) < slop && Math.abs(dy) < slop) {
                            return;
                        }
                        if (Math.abs(dx) >= Math.abs(dy)) {
                            axis = "x";
                        } else if (dy > 0) {
                            axis = "down";
                            slot.pulledDown();
                            return;
                        } else {
                            axis = "up";
                        }
                    }
                    if (axis === "x") {
                        const dismissible = slot.iface && slot.iface.closable;
                        if (!detached && dismissible && Math.abs(dx) >= 72) {
                            detached = true;
                            detachDir = dx > 0 ? 1 : -1;
                            swipeSpring.response = 0.2221;
                            swipeSpring.dampingRatio = 0.95;
                            swipeSpring.animateTo(dx);
                        } else if (detached && Math.abs(dx) <= 56) {
                            detached = false;
                            swipeSpring.response = 0.2155;
                            swipeSpring.dampingRatio = 0.95;
                            swipeSpring.animateTo(dx * 0.5);
                        } else if (detached) {
                            swipeSpring.animateTo(dx);
                        } else {
                            const factor = dismissible ? 0.5 : 0.5 * 0.65;
                            if (swipeSpring.running) {
                                swipeSpring.animateTo(dx * factor);
                            } else {
                                swipeSpring.jumpTo(dx * factor);
                            }
                        }
                    } else if (axis === "up") {
                        slot.dragY = Math.min(0, dy);
                    }
                }

                onReleased: mouse => {
                    if (mouse.button !== Qt.LeftButton) {
                        return;
                    }
                    const v = velocity();
                    if (axis === "x") {
                        const fast = Math.abs(v.x) >= 500;
                        const dismissible = slot.iface && slot.iface.closable;
                        const dismiss = dismissible && (detached ? !(fast && Math.sign(v.x) !== detachDir) : fast);
                        if (dismiss) {
                            const dir = detached ? detachDir : (v.x > 0 ? 1 : -1);
                            const target = dir * (slot.width + 48);
                            const distance = Math.abs(target - swipeSpring.value);
                            swipeSpring.stop();
                            flyAnim.from = swipeSpring.value;
                            flyAnim.to = target;
                            if (Math.abs(v.x) > 0) {
                                flyAnim.duration = Math.max(1, Math.round(Math.min(400, distance * 1000 / Math.abs(v.x)) * M3.motionScale));
                                flyAnim.easing.type = Easing.Linear;
                            } else {
                                flyAnim.duration = Math.max(1, Math.round(200 * M3.motionScale));
                                flyAnim.easing.type = Easing.BezierSpline;
                                flyAnim.easing.bezierCurve = [0.4, 0, 1, 1, 1, 1];
                            }
                            flyAnim.start();
                        } else {
                            swipeSpring.response = 0.2679;
                            swipeSpring.dampingRatio = 0.6;
                            swipeSpring.animateTo(0, v.x);
                        }
                    } else if (axis === "up") {
                        if (slot.dragY < -Qt.styleHints.startDragDistance || v.y < -500) {
                            slot.swipedUp();
                        } else {
                            slot.dragY = 0;
                        }
                    }
                    samples = [];
                }

                onCanceled: {
                    if (axis === "x") {
                        swipeSpring.response = 0.2679;
                        swipeSpring.dampingRatio = 0.6;
                        swipeSpring.animateTo(0);
                    }
                    slot.dragY = 0;
                    axis = "";
                    samples = [];
                }

                onPressAndHold: mouse => {
                    if (mouse.button !== Qt.LeftButton || axis !== "" || slot.leaving || !slot.iface || !loader.item) {
                        mouse.accepted = false;
                        return;
                    }
                    loader.item.openMenu(mouse.x - 16, mouse.y - 16);
                }

                onClicked: mouse => {
                    if (axis !== "" || slot.leaving || !slot.iface) {
                        return;
                    }
                    if (mouse.button === Qt.RightButton) {
                        if (loader.item) {
                            loader.item.openMenu(mouse.x - 16, mouse.y - 16);
                        }
                    } else if (mouse.button === Qt.MiddleButton) {
                        if (slot.iface.closable) {
                            slot.iface.closeClicked();
                        }
                    } else {
                        slot.tapped();
                    }
                }
            }

            Loader {
                id: loader
                x: 16
                y: 16 - slot.visTop
                width: card.width - 32
                active: slot.iface !== null
                opacity: slot.contentAlpha
                sourceComponent: Delegates.DelegatePopup {
                    width: card.width - 32
                    modelInterface: slot.iface || placeholder
                }
            }
        }

        HoverHandler {
            id: hover
            enabled: !slot.leaving
        }

        Components.DismissButton {
            id: dismiss
            x: card.width - width
            y: slot.visTop
            shown: hover.hovered && !slot.leaving && !slot.menuOpen
            visible: opacity > 0 && Boolean(slot.iface && slot.iface.closable)
            onClicked: slot.iface.closeClicked()
        }
    }
}
