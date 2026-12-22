/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

Item {
    id: root

    visible: false

    required property QtObject controller
    property Item list: null
    property real room: 0
    property real restHeight: 0

    property real climb: 0
    readonly property bool tall: list !== null && list.stackLength > restHeight
    readonly property real scrolled: list ? list.scrolled : 0
    readonly property bool running: fling.running || turn.running
    property bool grabbed: false
    property real extra: 0

    readonly property real friction: 0.015 * 9.80665 * 39.37 * 160 * 0.84
    readonly property real rate: Math.log(0.78) / Math.log(0.9)

    onTallChanged: settle()

    function settle(): void {
        if (!tall && climb > 0 && !grabbed && controller.opening) {
            back.jumpTo(climb);
            back.animateTo(0, 0);
        }
    }

    function reset(): void {
        halt();
        climb = 0;
        extra = 0;
    }

    function halt(): void {
        fling.stop();
        turn.stop();
        back.stop();
    }

    function canMove(down: bool): bool {
        if (!list) {
            return false;
        }
        if (down) {
            return climb > 0.5 || list.scrolled > 0.5;
        }
        return tall && climb < room - 0.5 || list.scrolled < list.scrollRoom - 0.5;
    }

    function moveBy(upwards: real): real {
        let left = upwards;
        if (left > 0) {
            if (tall && climb < room) {
                const step = Math.min(left, room - climb);
                climb += step;
                left -= step;
            }
            if (left > 0 && list) {
                left -= list.scrollBy(left);
            }
        } else if (left < 0) {
            if (list) {
                left -= list.scrollBy(left);
            }
            if (left < 0 && climb > 0) {
                const step = Math.max(left, -climb);
                climb += step;
                left -= step;
            }
        }
        return Math.abs(left) < 0.01 ? 0 : left;
    }

    function grab(): void {
        halt();
        grabbed = true;
        extra = 0;
        controller.beginPull();
    }

    function dragBy(downwards: real): void {
        const pulled = controller.pullOrigin + extra;
        let left = downwards;
        if (pulled * left < 0) {
            const eased = Math.abs(left) >= Math.abs(pulled) ? -pulled : left;
            extra += eased;
            left -= eased;
        }
        if (left !== 0) {
            extra -= moveBy(-left);
        }
        controller.pullTo(extra);
    }

    function release(downwards: var): void {
        const speed = downwards ?? 0;
        grabbed = false;
        if (Math.abs(speed) > 1 && canMove(speed > 0)) {
            controller.endPull(0);
            throwBy(-speed);
        } else {
            controller.endPull(speed);
        }
        settle();
    }

    function throwBy(upwards: real): void {
        halt();
        const pace = Math.max(-8000, Math.min(8000, upwards));
        const force = Math.log(0.35 * Math.abs(pace) / friction);
        fling.length = Math.exp(force / (rate - 1));
        fling.reach = Math.sign(pace) * friction * Math.exp(rate / (rate - 1) * force);
        fling.passed = 0;
        fling.gone = 0;
        fling.start();
    }

    function turnBy(upwards: real): void {
        fling.stop();
        back.stop();
        const left = (turn.running ? turn.goal - turn.gone : 0) + upwards;
        if (!canMove(left < 0)) {
            turn.stop();
            return;
        }
        turn.goal = left;
        turn.gone = 0;
        turn.passed = 0;
        turn.length = Math.min(100, Math.abs(left)) / 1000;
        turn.start();
    }

    function curve(at: real): real {
        if (at >= 1) {
            return 1;
        }
        let low = 0;
        let high = 1;
        for (let step = 0; step < 20; ++step) {
            const x = (low + high) / 2;
            if (3 * x * (1 - x) * ((1 - x) * 0.175 + x * 0.35) + x * x * x < at) {
                low = x;
            } else {
                high = x;
            }
        }
        const x = (low + high) / 2;
        return 3 * x * (1 - x) * ((1 - x) * 0.5 + x) + x * x * x;
    }

    FrameAnimation {
        id: fling

        property real length: 0
        property real reach: 0
        property real passed: 0
        property real gone: 0

        onTriggered: {
            const before = passed;
            passed = Math.min(length, passed + Math.min(frameTime, 0.1));
            const at = reach * root.curve(passed / length);
            const step = at - gone;
            gone = at;
            const left = root.moveBy(step);
            if (Math.abs(left) > 0.5) {
                stop();
                root.controller.overrun(-step / Math.max(0.001, passed - before));
            } else if (passed >= length) {
                stop();
            }
        }
    }

    FrameAnimation {
        id: turn

        property real length: 0
        property real goal: 0
        property real passed: 0
        property real gone: 0

        onTriggered: {
            passed = Math.min(length, passed + Math.min(frameTime, 0.1));
            const at = goal * passed / length;
            const step = at - gone;
            gone = at;
            if (Math.abs(root.moveBy(step)) > 0.5 || passed >= length) {
                stop();
            }
        }
    }

    MSpring {
        id: back
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(1500)
        onValueChanged: {
            if (running) {
                root.climb = Math.max(0, value);
            }
        }
        onSettled: root.climb = 0
    }
}
