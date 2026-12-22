/*
    SPDX-FileCopyrightText: 2014-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Window

import org.kde.layershell as LayerShell
import org.kde.notificationmanager as NotificationManager

import org.kernora.m3

import "components" as Components

Window {
    id: hun

    property bool shadeOpen: false
    property int statusBarHeight: 0
    property int cardWidth: M3.classic ? 400 : 380
    readonly property int pad: 24
    readonly property int restY: statusBarHeight + 8

    property QtObject current: null
    property var queue: []
    property var snoozed: ({})
    property bool framed: false

    property var shadeLocator: null
    property var handoffId: null
    property bool handoffLanded: false
    property bool handoffSettled: false
    property bool settleLate: false

    readonly property bool active: slotA.busy || slotB.busy
    readonly property bool replying: current !== null && current.modelInterface.replying
    readonly property QtObject currentSlot: current === null ? null : slotA.entry === current ? slotA : slotB.entry === current ? slotB : null

    signal expandShade

    LayerShell.Window.scope: "critical-notification"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: replying ? LayerShell.Window.KeyboardInteractivityExclusive : LayerShell.Window.KeyboardInteractivityNone

    flags: Qt.FramelessWindowHint
    color: "transparent"
    title: "Kernora heads-up notification"
    width: Screen.width > 0 ? Screen.width : 1920
    height: Screen.height > 0 ? Screen.height : 1080
    visible: active

    onVisibleChanged: {
        if (!visible) {
            framed = false;
        }
    }

    onFrameSwapped: {
        if (!framed) {
            framed = true;
            slotA.go();
            slotB.go();
        }
    }

    onShadeOpenChanged: {
        if (shadeOpen) {
            hideAll();
        } else {
            endHandoff();
        }
    }

    onReplyingChanged: stickyChanged(currentSlot)

    property QtObject inputMask: null

    Component.onCompleted: {
        try {
            inputMask = Qt.createQmlObject("import org.kernora.shell\nWindowInputMask {}", hun, "HeadsUpInputMask");
            inputMask.window = hun;
            inputMask.rect = Qt.binding(() => {
                const slot = hun.currentSlot;
                if (!slot) {
                    return Qt.rect(0, 0, 0, 0);
                }
                const r = slot.inputRect;
                return Qt.rect(slot.x + r.x, slot.y + r.y, r.width, r.height);
            });
        } catch (e) {
            inputMask = null;
        }
    }

    function isSnoozed(entry) {
        const until = snoozed[entry.appKey] || 0;
        return until > Date.now();
    }

    function release(entry) {
        if (!entry || entry.removed) {
            return;
        }
        const mi = entry.modelInterface;
        if (mi.notificationType === NotificationManager.Notifications.JobType
                && mi.jobState !== NotificationManager.Notifications.JobStateStopped) {
            mi.dismissClicked();
        } else {
            entry.expired();
        }
    }

    function slotFor(entry) {
        if (!entry) {
            return null;
        }
        if (slotA.entry === entry) {
            return slotA;
        }
        if (slotB.entry === entry) {
            return slotB;
        }
        return null;
    }

    function dropFrozen(slot) {
        const frozen = slot.frozen;
        slot.frozen = null;
        if (frozen) {
            frozen.destroy();
        }
    }

    function freeSlot() {
        if (!slotA.busy) {
            return slotA;
        }
        if (!slotB.busy) {
            return slotB;
        }
        const slot = slotA.entry !== current && slotA.leaving ? slotA : slotB;
        finishSlot(slot);
        return slot;
    }

    function finishSlot(slot) {
        if (slot.mode === "toShade") {
            slot.mode = "docked";
            handoffLanded = true;
            if (settleLate) {
                settleLate = false;
                handoffSettled = true;
            }
            undock.slot = slot;
            undock.restart();
            return;
        }
        const entry = slot.entry;
        slot.clear();
        dropFrozen(slot);
        if (entry && entry !== current) {
            release(entry);
        }
    }

    function startSlots() {
        if (framed) {
            slotA.go();
            slotB.go();
        }
    }

    function sortQueue() {
        queue.sort((a, b) => (Number(b.critical) - Number(a.critical)) || (b.arrival - a.arrival));
    }

    function takeNext() {
        sortQueue();
        const next = queue.shift();
        const dropped = queue;
        queue = [];
        dropped.forEach(entry => release(entry));
        return next;
    }

    function show(entry, cycling) {
        const now = Date.now();
        entry.postTime = now + 700;
        entry.earliestRemoval = now + 500;
        entry.pausedAt = 0;
        current = entry;
        const slot = freeSlot();
        const other = slot === slotA ? slotB : slotA;
        slot.z = 2;
        other.z = 1;
        slot.present(entry, cycling ? "cycleIn" : "appear", cycling ? -8 : -(restY + 32));
        startSlots();
        reschedule();
    }

    function add(entry) {
        entry.arrival = Date.now();
        const timerState = entry.modelInterface.timerState;
        if (shadeOpen || isSnoozed(entry) || timerState === "running" || timerState === "paused") {
            Qt.callLater(() => release(entry));
            return;
        }
        if (current === null) {
            show(entry, false);
            return;
        }
        queue.push(entry);
        if (entry.critical || queue.length === 1) {
            reschedule();
        }
    }

    function update(entry) {
        if (entry === current) {
            const now = Date.now();
            entry.postTime = Math.max(entry.postTime, now);
            entry.earliestRemoval = now + 500;
            reschedule();
        } else if (entry.critical && queue.indexOf(entry) >= 0) {
            reschedule();
        }
    }

    function copyOf(mi) {
        const props = {};
        frozenKeys.forEach(key => props[key] = mi[key]);
        return frozenComponent.createObject(hun, props);
    }

    function remove(entry) {
        entry.removed = true;
        const index = queue.indexOf(entry);
        if (index >= 0) {
            queue.splice(index, 1);
            return;
        }
        const slot = slotFor(entry);
        if (!slot) {
            return;
        }
        const copy = copyOf(entry.modelInterface);
        dropFrozen(slot);
        slot.frozen = copy;
        slot.freeze(copy);
        if (entry === current) {
            advance();
        }
    }

    function advance() {
        const old = current;
        if (!old) {
            return;
        }
        timer.stop();
        const oldSlot = slotFor(old);
        current = null;
        if (queue.length > 0) {
            const next = takeNext();
            show(next, true);
            const newSlot = slotFor(next);
            if (oldSlot && oldSlot !== newSlot) {
                oldSlot.leave("cycleOut", 8 + Math.max(0, newSlot.cardHeight - oldSlot.cardHeight));
            }
        } else if (oldSlot) {
            oldSlot.leave("disappear", -(restY + 32));
        }
        startSlots();
    }

    function settleTime(entry, slot) {
        if (stuck(slot)) {
            return 0;
        }
        const now = Date.now();
        const post = entry.pausedAt > 0 ? entry.postTime + now - entry.pausedAt : entry.postTime;
        return Math.max(post + entry.effectiveTimeout, entry.pausedAt > 0 ? now + 500 : entry.earliestRemoval, now);
    }

    function shadeTarget(slot) {
        const spot = shadeLocator ? shadeLocator(handoffId) : null;
        const sx = hun.screen ? hun.screen.virtualX : 0;
        const sy = hun.screen ? hun.screen.virtualY : 0;
        if (!spot) {
            return { x: 0, y: slot.endY, radius: slot.endRadius, top: slot.endTop };
        }
        return { x: spot.x - sx - slot.x, y: spot.y - sy - restY, radius: spot.radius, top: spot.top };
    }

    function aim() {
        [slotA, slotB].forEach(slot => {
            if (slot.mode === "toShade") {
                const target = shadeTarget(slot);
                slot.endX = target.x;
                slot.endY = target.y;
                slot.endRadius = target.radius;
                slot.endTop = target.top;
            }
        });
    }

    function endHandoff() {
        settleTimer.stop();
        undock.stop();
        [slotA, slotB].forEach(slot => {
            if (slot.docking) {
                slot.mode = "";
                finishSlot(slot);
            }
        });
        settleLate = false;
        handoffId = null;
        handoffLanded = false;
        handoffSettled = false;
    }

    function hideAll() {
        timer.stop();
        endHandoff();
        const handed = current;
        const handedSlot = currentSlot;
        const all = queue.slice();
        queue = [];
        if (current) {
            all.push(current);
        }
        if (handed && handedSlot && !handedSlot.leaving && !handed.removed) {
            const settleAt = settleTime(handed, handedSlot);
            handoffId = handed.notificationId;
            if (settleAt > 0) {
                settleTimer.interval = Math.max(1, settleAt - Date.now());
                settleTimer.start();
            }
            handedSlot.dockTo(0, 17, M3.cornerCard);
            aim();
        }
        current = null;
        [slotA, slotB].forEach(slot => {
            if (slot.busy && !slot.docking) {
                finishSlot(slot);
            }
        });
        startSlots();
        all.forEach(entry => release(entry));
    }

    function paused(slot) {
        return slot.hovered || slot.interacting;
    }

    function stuck(slot) {
        return slot.expanded || slot.menuOpen || replying || current.effectiveTimeout <= 0;
    }

    function duration(entry) {
        const base = entry.effectiveTimeout;
        if (queue.length === 0) {
            return base;
        }
        sortQueue();
        const next = queue[0];
        if (next.critical) {
            return -1;
        }
        if (entry.critical || entry.modelInterface.replying) {
            return base;
        }
        return 1000;
    }

    function reschedule() {
        timer.stop();
        const slot = currentSlot;
        if (!current || !slot || slot.leaving || current.pausedAt > 0) {
            return;
        }
        const d = duration(current);
        if (d < 0) {
            advance();
            return;
        }
        if (stuck(slot)) {
            return;
        }
        const finish = Math.max(current.postTime + d, current.earliestRemoval);
        timer.interval = Math.max(1, finish - Date.now());
        timer.start();
    }

    function pauseChanged(slot) {
        if (!current || slot !== currentSlot) {
            return;
        }
        const now = Date.now();
        if (paused(slot)) {
            if (current.pausedAt <= 0) {
                current.pausedAt = now;
            }
            timer.stop();
            return;
        }
        if (current.pausedAt > 0) {
            current.postTime += now - current.pausedAt;
            current.pausedAt = 0;
            current.earliestRemoval = now + 500;
        }
        reschedule();
    }

    function stickyChanged(slot) {
        if (!current || slot !== currentSlot) {
            return;
        }
        if (!stuck(slot)) {
            current.earliestRemoval = Date.now() + 500;
        }
        reschedule();
    }

    function snooze(entry) {
        snoozed[entry.appKey] = Date.now() + 60000;
        const kept = [];
        queue.forEach(other => {
            if (other.appKey === entry.appKey) {
                release(other);
            } else {
                kept.push(other);
            }
        });
        queue = kept;
    }

    function tap(entry) {
        if (!entry || entry !== current || entry.removed || Date.now() < entry.postTime) {
            return;
        }
        if (entry.modelInterface.hasDefaultAction) {
            entry.modelInterface.defaultActionInvoked();
        }
    }

    function swipedAway(slot) {
        const entry = slot.entry;
        const wasCurrent = entry !== null && entry === current;
        slot.clear();
        dropFrozen(slot);
        if (wasCurrent) {
            timer.stop();
            current = null;
        }
        if (entry && !entry.removed) {
            entry.modelInterface.closeClicked();
        }
        if (wasCurrent && queue.length > 0) {
            show(takeNext(), false);
        }
    }

    function swipedUp(slot) {
        const entry = slot.entry;
        if (!entry || entry !== current) {
            return;
        }
        snooze(entry);
        timer.stop();
        current = null;
        slot.leave("flyAway", -(restY + 32));
        if (queue.length > 0) {
            show(takeNext(), false);
        }
        startSlots();
    }

    readonly property var frozenKeys: [
        "maximumLineCount", "bodyCursorShape", "notificationType", "applicationIconSource", "desktopEntry",
        "applicationName", "notifyRcName", "originName", "summary", "time", "category", "configurable", "dismissable", "dismissed", "closable",
        "body", "accessibleDescription", "icon", "iconName", "urls", "urgency", "jobState", "percentage",
        "jobError", "suspendable", "killable", "configureActionLabel", "actionNames", "actionLabels",
        "hasDefaultAction", "hasReplyAction", "replyActionLabel", "replyPlaceholderText", "replySubmitButtonText",
        "replySubmitButtonIconName", "androidData", "androidDataId", "androidReady", "notificationId"
    ]

    property Component frozenComponent: Component {
        Components.ModelInterface {}
    }

    Timer {
        id: timer
        onTriggered: hun.advance()
    }

    Timer {
        id: settleTimer
        onTriggered: {
            if (hun.handoffLanded) {
                hun.handoffSettled = true;
            } else {
                hun.settleLate = true;
            }
        }
    }

    Timer {
        id: undock
        property Item slot: null
        interval: 64
        onTriggered: {
            if (slot && slot.mode === "docked") {
                slot.mode = "";
                hun.finishSlot(slot);
            }
        }
    }

    Timer {
        interval: 16
        repeat: true
        running: slotA.mode === "toShade" || slotB.mode === "toShade"
        onTriggered: hun.aim()
    }

    HeadsUpCard {
        id: slotA
        property QtObject frozen: null
        x: hun.width - hun.pad - hun.cardWidth
        width: hun.cardWidth
        height: hun.height
        restY: hun.restY
        onTapped: hun.tap(slotA.entry)
        onSwipedAway: hun.swipedAway(slotA)
        onSwipedUp: hun.swipedUp(slotA)
        onPulledDown: hun.expandShade()
        onFinished: hun.finishSlot(slotA)
        onHoveredChanged: {
            if (hovered && entry) {
                entry.hoverEntered();
            }
            hun.pauseChanged(slotA);
        }
        onInteractingChanged: hun.pauseChanged(slotA)
        onExpandedChanged: hun.stickyChanged(slotA)
        onMenuOpenChanged: hun.stickyChanged(slotA)
    }

    HeadsUpCard {
        id: slotB
        property QtObject frozen: null
        x: hun.width - hun.pad - hun.cardWidth
        width: hun.cardWidth
        height: hun.height
        restY: hun.restY
        onTapped: hun.tap(slotB.entry)
        onSwipedAway: hun.swipedAway(slotB)
        onSwipedUp: hun.swipedUp(slotB)
        onPulledDown: hun.expandShade()
        onFinished: hun.finishSlot(slotB)
        onHoveredChanged: {
            if (hovered && entry) {
                entry.hoverEntered();
            }
            hun.pauseChanged(slotB);
        }
        onInteractingChanged: hun.pauseChanged(slotB)
        onExpandedChanged: hun.stickyChanged(slotB)
        onMenuOpenChanged: hun.stickyChanged(slotB)
    }
}
