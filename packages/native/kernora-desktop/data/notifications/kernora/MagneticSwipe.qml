/*
    SPDX-FileCopyrightText: 2025-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

QtObject {
    id: magnet

    property var findTargets: null
    property var slots: []
    property string phase: "idle"
    property var buffer: []
    property bool recording: true
    property real direction: 0
    property real lastTranslation: 0

    signal dismissed(var closer)

    readonly property var translationMultipliers: [0.04, 0.12, 0.5, 0.12, 0.04]
    readonly property var roundnessMultipliers: [0.5, 0.7, 0.9, 1.0, 0.9, 0.7, 0.5]
    readonly property real reduction: 0.65
    readonly property real detachThreshold: 72
    readonly property real attachThreshold: 56
    readonly property real dismissVelocity: 500
    readonly property real minDismissVelocity: 2000
    readonly property real maxPreDetachRoundness: 0.8
    readonly property real detachResponse: 2 * Math.PI / Math.sqrt(800)
    readonly property real snapResponse: 2 * Math.PI / Math.sqrt(550)
    readonly property real attachResponse: 2 * Math.PI / Math.sqrt(850)

    function alive(item) {
        return item !== null && item !== undefined && typeof item.roundTo === "function";
    }

    function each(unit, fn) {
        if (!unit) {
            return;
        }
        for (const item of unit.items) {
            if (alive(item)) {
                fn(item);
            }
        }
    }

    function first(unit) {
        if (!unit) {
            return null;
        }
        const items = unit.items.filter(alive);
        return items.length > 0 ? items[0] : null;
    }

    function last(unit) {
        if (!unit) {
            return null;
        }
        const items = unit.items.filter(alive);
        return items.length > 0 ? items[items.length - 1] : null;
    }

    function swiped() {
        return slots.length === 7 ? slots[3] : null;
    }

    function listenerAt(i) {
        const unit = slots.length === 7 ? slots[i + 1] : null;
        return unit && unit.listener ? unit : null;
    }

    function resetEstimator() {
        buffer = [];
        recording = true;
        direction = 0;
    }

    function record(translation) {
        if (!recording) {
            return;
        }
        buffer.push(translation);
        while (buffer.length > 10) {
            buffer.shift();
        }
    }

    function halt() {
        recording = false;
        const offset = 10 - buffer.length;
        let sum = 0;
        for (let i = 0; i < buffer.length; ++i) {
            const x = (offset + i + 1) / 10;
            sum += buffer[i] * (-0.45 * Math.cos(Math.PI * x) + 0.55);
        }
        direction = Math.sign(sum);
    }

    function resetRoundness() {
        for (const unit of slots) {
            const top = first(unit);
            const bottom = last(unit);
            if (top) {
                top.roundTo(0, top === bottom ? 0 : top.swipeBottom, true);
            }
            if (bottom && bottom !== top) {
                bottom.roundTo(bottom.swipeTop, 0, true);
            }
        }
    }

    function setRoundness(set, animate) {
        for (let i = 0; i < 7; ++i) {
            const unit = slots[i];
            const top = first(unit);
            const bottom = last(unit);
            if (!top) {
                continue;
            }
            if (top === bottom) {
                top.roundTo(set[i][0], set[i][1], animate);
            } else {
                top.roundTo(set[i][0], top.swipeBottom, animate);
                bottom.roundTo(bottom.swipeTop, set[i][1], animate);
            }
        }
    }

    function begin(lead) {
        if (phase !== "idle" || !findTargets) {
            return false;
        }
        const targets = findTargets(lead);
        if (!targets || targets.length !== 7) {
            return false;
        }
        resetRoundness();
        for (const unit of targets) {
            each(unit, item => item.magnetHalt());
        }
        resetEstimator();
        slots = targets;
        phase = "targets";
        return true;
    }

    function canSwipedBeDismissed() {
        const unit = swiped();
        return unit !== null && unit.dismissible;
    }

    function move(translation) {
        lastTranslation = translation;
        const dismissible = canSwipedBeDismissed();
        if (phase === "targets") {
            record(translation);
            pullTargets(translation, dismissible);
            phase = "pulling";
        } else if (phase === "pulling") {
            record(translation);
            updateRoundness(translation, false);
            if (dismissible) {
                pullDismissibleRow(translation);
            } else {
                pullTargets(translation, false);
            }
        } else if (phase === "detached") {
            record(translation);
            translateDetachedRow(translation);
        }
    }

    function updateRoundness(translation, animate) {
        const normalized = Math.abs(translationMultipliers[2] * translation) / detachThreshold;
        const capped = Math.max(0, Math.min(maxPreDetachRoundness, normalized));
        const set = [];
        for (let i = 0; i < 7; ++i) {
            const roundness = roundnessMultipliers[i] * capped;
            if (i === 0) {
                set.push([0, roundness]);
            } else if (i === 6) {
                set.push([roundness, 0]);
            } else {
                set.push([roundness, roundness]);
            }
        }
        setRoundness(set, animate);
    }

    function pullDismissibleRow(translation) {
        if (Math.abs(translation) >= detachThreshold) {
            halt();
            snapNeighborsBack();
            detach(translation);
            phase = "detached";
        } else {
            pullTargets(translation, true);
        }
    }

    function pullTargets(translation, swipedDismissible) {
        for (let i = 0; i < 5; ++i) {
            const unit = listenerAt(i);
            if (!unit) {
                continue;
            }
            const factor = !swipedDismissible || !unit.dismissible ? reduction : 1;
            const target = translationMultipliers[i] * translation * factor;
            each(unit, item => item.magnetTo(target));
        }
    }

    function snapNeighborsBack(velocity) {
        for (let i = 0; i < 5; ++i) {
            if (i === 2) {
                continue;
            }
            const unit = listenerAt(i);
            const v = velocity === undefined ? 0 : velocity * translationMultipliers[i];
            each(unit, item => item.magnetForce(0, snapResponse, 0.6, v));
        }
    }

    function detach(translation) {
        const lead = first(swiped());
        const v = direction * Math.abs(lead ? lead.swipeVelocity : 0);
        each(swiped(), item => item.magnetForce(translation, detachResponse, 0.95, v));
        setRoundness([[0, 0], [0, 0], [0, 1], [1, 1], [1, 0], [0, 0], [0, 0]], true);
    }

    function translateDetachedRow(translation) {
        if (Math.abs(translation) <= attachThreshold) {
            updateRoundness(translation, true);
            attach(translation);
            phase = "pulling";
        } else {
            each(swiped(), item => item.magnetTo(translation));
        }
    }

    function attach(translation) {
        const lead = first(swiped());
        const speed = Math.abs(lead ? lead.swipeVelocity : 0);
        for (let i = 0; i < 5; ++i) {
            const unit = listenerAt(i);
            const target = translationMultipliers[i] * translation;
            const v = i === 2 ? -direction * speed : 0;
            each(unit, item => item.magnetForce(target, attachResponse, 0.95, v));
        }
        resetEstimator();
    }

    function end(velocity, width) {
        const unit = swiped();
        const lead = first(unit);
        if (!unit || !lead || phase === "idle") {
            phase = "idle";
            return;
        }
        const fast = Math.abs(velocity) >= dismissVelocity;
        let dismiss = false;
        if (unit.dismissible) {
            dismiss = phase === "detached" ? !(fast && direction !== Math.sign(velocity)) : fast;
        }
        const rowX = lead.swipeX;
        if (dismiss) {
            let v = velocity;
            if (phase === "detached" && direction !== 0) {
                v = direction * Math.max(minDismissVelocity, Math.abs(velocity));
            }
            const fastEnough = Math.abs(velocity) > dismissVelocity && (velocity > 0) === (rowX > 0);
            const left = (Math.abs(v) > dismissVelocity && v < 0) || rowX < 0;
            const target = (left ? -1 : 1) * width;
            const duration = v !== 0 ? Math.min(400, Math.abs(target - rowX) * 1000 / Math.abs(v)) : 200;
            if (phase === "pulling") {
                snapNeighborsBack(v);
            }
            phase = "idle";
            resetEstimator();
            fly(unit, target, duration, !fastEnough);
        } else {
            if (phase === "pulling") {
                snapNeighborsBack(velocity);
            }
            phase = "idle";
            resetEstimator();
            each(unit, item => item.snapBack(velocity));
        }
    }

    function fly(unit, target, duration, accelerate) {
        const lead = first(unit);
        each(unit, item => item.flyOut(target, duration, accelerate, item === lead ? () => {
            if (magnet.phase === "idle") {
                magnet.resetRoundness();
            }
            magnet.dismissed(alive(unit.closer) ? unit.closer : null);
        } : null));
    }

    function snappedBack() {
        if (phase === "idle") {
            resetRoundness();
        }
    }
}
