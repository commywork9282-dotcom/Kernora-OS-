/*
    SPDX-FileCopyrightText: 2014-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Templates as T

import org.kernora.m3

T.Control {
    id: swipeDelegate

    property bool draggable
    property var magnet: null
    readonly property real swipeX: spring.value
    readonly property real swipeFade: 1 - Math.min(1, Math.abs(spring.value) / Math.max(1, width) / 0.6)
    property real swipeTop: 0
    property real swipeBottom: 0
    property real swipeVelocity: 0
    readonly property bool swiping: drag.active || spring.running || fly.running || Math.abs(spring.value) > 0.5

    property var flown: null
    property real snapFrom: 0

    signal dismissRequested

    function close() {
        flyOut(width, 200, true, () => swipeDelegate.dismissRequested());
    }

    function magnetHalt() {
        fly.stop();
        snapFrom = 0;
        spring.stop();
    }

    function magnetTo(x) {
        fly.stop();
        if (spring.running) {
            spring.animateTo(x);
        } else {
            spring.jumpTo(x);
        }
    }

    function magnetForce(x, response, damping, velocity) {
        fly.stop();
        snapFrom = 0;
        spring.response = response;
        spring.dampingRatio = damping;
        spring.animateTo(x, velocity);
    }

    function snapBack(velocity) {
        fly.stop();
        snapFrom = spring.value;
        spring.response = 2 * Math.PI / Math.sqrt(550);
        spring.dampingRatio = 0.52;
        spring.animateTo(0, velocity);
    }

    function flyOut(target, duration, accelerate, done) {
        spring.stop();
        snapFrom = 0;
        flown = done;
        fly.from = spring.value;
        fly.to = target;
        fly.duration = Math.max(1, Math.round(duration * M3.motionScale));
        if (accelerate) {
            fly.easing.type = Easing.BezierSpline;
            fly.easing.bezierCurve = [0.4, 0, 1, 1, 1, 1];
        } else {
            fly.easing.type = Easing.Linear;
        }
        fly.start();
    }

    function roundTo(top, bottom, animate) {
        topAnim.stop();
        bottomAnim.stop();
        if (animate && M3.motionScale > 0) {
            topAnim.to = top;
            bottomAnim.to = bottom;
            topAnim.start();
            bottomAnim.start();
        } else {
            swipeTop = top;
            swipeBottom = bottom;
        }
    }

    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    padding: 0

    MSpring {
        id: spring

        onValueChanged: {
            if (swipeDelegate.snapFrom !== 0 && Math.sign(value) !== Math.sign(swipeDelegate.snapFrom)) {
                swipeDelegate.snapFrom = 0;
                if (swipeDelegate.magnet) {
                    swipeDelegate.magnet.snappedBack();
                }
            }
        }
        onSettled: {
            if (swipeDelegate.snapFrom !== 0) {
                swipeDelegate.snapFrom = 0;
                if (swipeDelegate.magnet) {
                    swipeDelegate.magnet.snappedBack();
                }
            }
        }
    }

    NumberAnimation {
        id: fly
        target: spring
        property: "value"
        onFinished: {
            const done = swipeDelegate.flown;
            swipeDelegate.flown = null;
            if (done) {
                done();
            }
        }
    }

    NumberAnimation {
        id: topAnim
        target: swipeDelegate
        property: "swipeTop"
        duration: Math.round(200 * M3.motionScale)
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
    }

    NumberAnimation {
        id: bottomAnim
        target: swipeDelegate
        property: "swipeBottom"
        duration: Math.round(200 * M3.motionScale)
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
    }

    DragHandler {
        id: drag

        property real origin: 0
        property real start: 0
        property bool magnetic: false
        property var samples: []

        function track() {
            const stamp = Date.now();
            samples.push({ t: stamp, x: centroid.scenePosition.x });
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
                return 0;
            }
            const a = samples[0];
            const b = samples[samples.length - 1];
            return (b.x - a.x) / (Math.max(1, b.t - a.t) / 1000);
        }

        function constrained(delta) {
            if (magnetic && swipeDelegate.magnet.canSwipedBeDismissed()) {
                return delta;
            }
            const size = Math.max(1, swipeDelegate.width);
            const maxScroll = 0.3 * size;
            if (Math.abs(delta) >= size) {
                return delta > 0 ? maxScroll : -maxScroll;
            }
            return maxScroll * Math.sin(delta / size * Math.PI / 2);
        }

        target: null
        enabled: swipeDelegate.draggable && swipeDelegate.magnet !== null
        acceptedButtons: Qt.LeftButton
        yAxis.enabled: false
        dragThreshold: 16
        grabPermissions: PointerHandler.CanTakeOverFromAnything

        onActiveChanged: {
            if (active) {
                samples = [];
                origin = activeTranslation.x;
                start = swipeDelegate.swipeX / 0.5;
                magnetic = swipeDelegate.magnet.begin(swipeDelegate);
                track();
            } else if (magnetic) {
                magnetic = false;
                swipeDelegate.swipeVelocity = velocity();
                swipeDelegate.magnet.end(swipeDelegate.swipeVelocity, swipeDelegate.width);
                samples = [];
            }
        }

        onActiveTranslationChanged: {
            if (!active || !magnetic) {
                return;
            }
            track();
            swipeDelegate.swipeVelocity = velocity();
            swipeDelegate.magnet.move(start + constrained(activeTranslation.x - origin));
        }

        onCanceled: {
            if (magnetic) {
                magnetic = false;
                swipeDelegate.magnet.end(0, swipeDelegate.width);
            }
        }
    }
}
