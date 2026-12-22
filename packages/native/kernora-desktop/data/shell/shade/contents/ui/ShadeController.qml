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

    readonly property real sag: slack.value
    property real slideDamping: 0.8
    property real spreadDamping: 0.8
    readonly property real flingResponse: 2 * Math.PI / Math.sqrt(99)
    property real dragFrom: 0
    property bool dragCommitted: false
    property real spreadFrom: 0
    property bool spreadCommitted: false
    property real pullOrigin: 0
    property var pullSamples: []
    property bool pulling: false
    property var finger: null

    MSpring {
        id: spring
        dampingRatio: root.phone ? root.slideDamping : 0.82
        response: root.phone ? root.flingResponse : 0.42
        walled: root.phone

        onValueChanged: root.checkRest()
        onRunningChanged: root.checkRest()
        onArrived: speed => {
            if (target > 0.5) {
                root.overrun(speed * root.travel);
            } else {
                slack.jumpTo(0);
            }
        }
    }

    MSpring {
        id: spread
        dampingRatio: root.spreadDamping
        response: root.flingResponse
        walled: true
        onArrived: speed => root.overrun(speed * root.spreadTravel)
    }

    MSpring {
        id: slack
        dampingRatio: 0.7
        response: 2 * Math.PI / Math.sqrt(300)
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

    function stretched(raw: real): real {
        return 48 * Math.tanh(raw / 230.4);
    }

    function overrun(speed: real): void {
        const share = slack.value / 48;
        slack.animateTo(0, (1 - share * share) * speed / 4.8);
    }

    function settle(motion: MSpring, to: real, speed: real): real {
        const left = to - motion.value;
        const haste = left * speed > 0 ? Math.abs(speed) / Math.max(Math.abs(left), 0.0005) : 0;
        return 0.8 - 0.4 * (1 - Math.exp(-0.3 * haste));
    }

    function landing(from: real, value: real, speed: real, length: real, committed: bool): real {
        const forward = (from > 0.5 ? -speed : speed) * length;
        if (Math.abs(forward) >= 125) {
            return forward > 0 ? 1 - from : from;
        }
        const moved = Math.abs(value - from);
        return moved > 0.5 || !committed && moved * length >= 56 ? 1 - from : from;
    }

    function follow(window: var): void {
        if (!finger) {
            try {
                finger = Qt.createQmlObject("import org.kernora.shell\nFingerSpeed {}", root, "ShadeFinger");
            } catch (error) {
                return;
            }
        }
        finger.watch(window);
    }

    function fingerSpeed(): var {
        return finger ? finger.downwards() : undefined;
    }

    function beginPull(): void {
        pulling = true;
        slack.stop();
        pullOrigin = 230.4 * Math.atanh(Math.max(-0.999, Math.min(0.999, slack.value / 48)));
        pullSamples = [];
    }

    function pullTo(downwards: real): void {
        const raw = pullOrigin + downwards;
        remember(pullSamples, raw);
        slack.jumpTo(stretched(raw));
    }

    function endPull(downwards: var): void {
        pulling = false;
        overrun(paceOf(pullSamples, downwards));
    }

    function remember(list: var, value: real): void {
        const now = Date.now();
        list.push({ t: now, v: value });
        while (list.length > 2 && now - list[0].t > 100) {
            list.shift();
        }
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
        slack.jumpTo(0);
    }

    function openTo(quick: bool): void {
        if (!shown) {
            resetSpread(quick ? 1 : 0);
        } else if (quick) {
            expand();
        } else {
            collapse();
        }
        open();
    }

    function beginSpread(): void {
        if (spreadActive) {
            return;
        }
        spreadCommitted = spread.running || stretch.running;
        spreadFrom = spreadCommitted ? 1 - Math.round(spread.target) : Math.round(spread.value);
        stretch.stop();
        spread.stop();
        slack.stop();
        spreadOrigin = spread.value;
        spreadSamples = [];
        spreadActive = true;
    }

    function spreadTo(downwards: real): void {
        if (!spreadActive) {
            beginSpread();
        }
        const raw = spreadOrigin + downwards / Math.max(1, spreadTravel);
        const kept = Math.max(0, Math.min(1, raw));
        remember(spreadSamples, raw);
        spread.jumpTo(kept);
        slack.jumpTo(stretched((raw - kept) * spreadTravel));
    }

    function endSpread(downwards: var): void {
        if (!spreadActive) {
            return;
        }
        spreadActive = false;
        const velocity = paceOf(spreadSamples, downwards === undefined ? downwards : downwards / Math.max(1, spreadTravel));
        if (slack.value !== 0) {
            overrun(velocity * spreadTravel);
            return;
        }
        const to = landing(spreadFrom, spread.value, velocity, spreadTravel, spreadCommitted);
        spreadDamping = settle(spread, to, velocity);
        spread.animateTo(to, velocity);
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
        dragCommitted = spring.running || slide.running;
        dragFrom = dragCommitted ? 1 - Math.round(spring.target) : Math.round(spring.value);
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
        remember(samples, raw);
        spring.jumpTo(resist(raw));
        if (phone) {
            slack.jumpTo(stretched(Math.max(0, raw - 1) * travel));
        }
    }

    function endDrag(downwards: var): void {
        if (!dragActive) {
            return;
        }
        dragActive = false;
        if (phone) {
            const velocity = paceOf(samples, downwards === undefined ? downwards : (inverted ? downwards : -downwards) / Math.max(1, travel));
            if (slack.value !== 0) {
                overrun(velocity * travel);
                return;
            }
            const to = landing(dragFrom, spring.value, velocity, travel, dragCommitted);
            slideDamping = settle(spring, to, velocity);
            spring.animateTo(to, velocity);
            return;
        }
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
            slideDamping = 0.8;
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

    function paceOf(list: var, speed: var): real {
        return speed === undefined ? speedOf(list) : speed;
    }

    function speedOf(list: var): real {
        if (list.length < 2) {
            return 0;
        }
        const first = list[0];
        const last = list[list.length - 1];
        if (phone && Date.now() - last.t > 40) {
            return 0;
        }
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
