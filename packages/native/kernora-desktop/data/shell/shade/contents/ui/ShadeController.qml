/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: root

    visible: false

    property real travel: 520
    property bool inverted: false
    property bool phone: false

    readonly property real expansion: spread.value
    readonly property bool expanding: spread.target > 0.5
    readonly property bool spreadDragging: spreadActive
    property real spreadTravel: 520
    property bool spreadActive: false
    property real spreadOrigin: 0
    property var spreadSamples: []

    readonly property real progress: spring.value
    readonly property bool dragging: dragActive
    readonly property bool shown: spring.value > 0.001 || dragActive || spring.running || slide.running
    readonly property bool opening: spring.target > 0.5
    readonly property bool resting: rested && !dragActive && spring.target > 0.5
    property bool rested: false

    property bool dragActive: false
    property real dragOrigin: 0
    property var samples: []

    MSpring {
        id: spring
        dampingRatio: root.phone ? 1 : 0.82
        response: 0.42

        onValueChanged: root.checkRest()
        onRunningChanged: root.checkRest()
    }

    MSpring {
        id: spread
        dampingRatio: 1
        response: 0.42
    }

    component Glide: NumberAnimation {
        id: glide
        property int length: 500
        duration: Math.max(1, Math.round(length * M3.motionScale))
        property: "value"
        easing.type: Easing.Bezier
        easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
    }

    Glide {
        id: slide
        target: spring
        onRunningChanged: root.checkRest()
    }

    Glide {
        id: stretch
        target: spread
    }

    function glideTo(animation: NumberAnimation, motion: MSpring, to: real, length: int): void {
        animation.stop();
        motion.stop();
        motion.target = to;
        if (M3.motionScale <= 0) {
            motion.jumpTo(to);
            return;
        }
        animation.length = length;
        animation.to = to;
        animation.start();
    }

    function expand(): void {
        glideTo(stretch, spread, 1, 500);
    }

    function collapse(): void {
        glideTo(stretch, spread, 0, 500);
    }

    function resetSpread(to: real): void {
        stretch.stop();
        spread.jumpTo(to);
    }

    function openTo(quick: bool): void {
        if (!shown) {
            resetSpread(0);
        }
        if (quick) {
            expand();
        } else if (shown) {
            collapse();
        }
        open();
    }

    function beginSpread(): void {
        if (spreadActive) {
            return;
        }
        stretch.stop();
        spread.stop();
        spreadOrigin = spread.value;
        spreadSamples = [];
        spreadActive = true;
    }

    function spreadTo(downwards: real): void {
        if (!spreadActive) {
            beginSpread();
        }
        const raw = spreadOrigin + downwards / Math.max(1, spreadTravel);
        const now = Date.now();
        spreadSamples.push({ t: now, v: raw });
        while (spreadSamples.length > 2 && now - spreadSamples[0].t > 100) {
            spreadSamples.shift();
        }
        spread.jumpTo(Math.max(0, Math.min(1, raw)));
    }

    function endSpread(): void {
        if (!spreadActive) {
            return;
        }
        spreadActive = false;
        const velocity = speedOf(spreadSamples);
        const target = Math.abs(velocity) > 0.8 ? (velocity > 0 ? 1 : 0) : spread.value > 0.5 ? 1 : 0;
        spread.animateTo(target, Math.max(-8, Math.min(8, velocity)));
    }

    function checkRest(): void {
        if (rested || dragActive || slide.running || spring.target < 0.5) {
            return;
        }
        if (!spring.running ? spring.value > 0.99 : Math.abs(spring.value - 1) < 0.01 && Math.abs(spring.velocity) < 0.1) {
            rested = true;
        }
    }

    function open(velocity: var): void {
        if (phone && velocity === undefined) {
            glideTo(slide, spring, 1, 500);
            return;
        }
        spring.animateTo(1, velocity === undefined ? spring.velocity : velocity);
    }

    function close(velocity: var): void {
        rested = false;
        if (phone && velocity === undefined) {
            glideTo(slide, spring, 0, 450);
            return;
        }
        spring.animateTo(0, velocity === undefined ? spring.velocity : velocity);
    }

    function toggle(): void {
        if (opening) {
            close();
        } else {
            open();
        }
    }

    function beginDrag(): void {
        if (dragActive) {
            return;
        }
        if (phone && !shown) {
            resetSpread(0);
        }
        slide.stop();
        spring.stop();
        rested = false;
        dragOrigin = spring.value;
        samples = [];
        dragActive = true;
    }

    function dragTo(upwards: real): void {
        if (!dragActive) {
            beginDrag();
        }
        const raw = dragOrigin + (inverted ? -upwards : upwards) / Math.max(1, travel);
        const now = Date.now();
        samples.push({ t: now, v: raw });
        while (samples.length > 2 && now - samples[0].t > 100) {
            samples.shift();
        }
        spring.jumpTo(resist(raw));
    }

    function endDrag(): void {
        if (!dragActive) {
            return;
        }
        dragActive = false;
        const velocity = measuredVelocity();
        let target;
        if (velocity > 1.2) {
            target = 1;
        } else if (velocity < -1.2) {
            target = 0;
        } else {
            target = spring.value > 0.5 ? 1 : 0;
        }
        spring.animateTo(target, Math.max(-8, Math.min(8, velocity)));
    }

    function cancelDrag(): void {
        if (dragActive) {
            dragActive = false;
            spring.animateTo(spring.value > 0.5 ? 1 : 0, 0);
        }
    }

    function resist(raw: real): real {
        if (raw <= 0) {
            return 0;
        }
        if (raw <= 1) {
            return raw;
        }
        if (phone) {
            return 1;
        }
        const over = raw - 1;
        return 1 + 0.08 * (1 - 1 / (over * 6 + 1));
    }

    function measuredVelocity(): real {
        return speedOf(samples);
    }

    function speedOf(list: var): real {
        if (list.length < 2) {
            return 0;
        }
        const first = list[0];
        const last = list[list.length - 1];
        const dt = (last.t - first.t) / 1000;
        if (dt <= 0) {
            return 0;
        }
        return (last.v - first.v) / dt;
    }

    property real scrollTravel: 0

    function scrollBy(upwards: real): void {
        if (!dragActive) {
            beginDrag();
            scrollTravel = 0;
        }
        scrollTravel += upwards;
        dragTo(scrollTravel);
        scrollEnd.restart();
    }

    Timer {
        id: scrollEnd
        interval: 120
        onTriggered: root.endDrag()
    }

    function wheelNotch(upwards: bool): void {
        if (phone) {
            if (!upwards) {
                if (opening) {
                    expand();
                } else {
                    openTo(false);
                }
            } else if (expanding) {
                collapse();
            } else {
                close();
            }
            return;
        }
        if (upwards !== inverted) {
            open();
        } else {
            close();
        }
    }
}
