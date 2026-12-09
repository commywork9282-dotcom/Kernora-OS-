/*
    SPDX-FileCopyrightText: 2025-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kernora.m3

FrameAnimation {
    id: move

    property real value: 0
    property real velocity: 0
    property real startOffset: 0
    property real damping: 0.68
    property bool endRequested: false
    readonly property real stiffness: 380
    readonly property real valueThreshold: 0.5
    readonly property real velocityThreshold: valueThreshold * 62.5

    signal settled

    function shift(delta: real): void {
        if (Math.abs(delta) < 0.01) {
            return;
        }
        if (M3.motionScale <= 0) {
            snap();
            return;
        }
        value += delta;
        startOffset = value;
        damping = 0.68;
        endRequested = false;
        if (!running) {
            velocity = 0;
            start();
        }
    }

    function snap(): void {
        stop();
        value = 0;
        velocity = 0;
        endRequested = false;
    }

    function finish(): void {
        snap();
        settled();
    }

    onTriggered: {
        if (endRequested) {
            finish();
            return;
        }
        const dt = Math.min(frameTime, 0.1) / Math.max(0.05, M3.motionScale);
        const w = Math.sqrt(stiffness);
        const x = value;
        const v = velocity;
        let nx = 0;
        let nv = 0;
        if (damping < 1) {
            const wd = w * Math.sqrt(1 - damping * damping);
            const e = Math.exp(-damping * w * dt);
            const c = Math.cos(wd * dt);
            const s = Math.sin(wd * dt);
            const b = (v + damping * w * x) / wd;
            nx = e * (x * c + b * s);
            nv = e * ((b * wd - damping * w * x) * c - (x * wd + damping * w * b) * s);
        } else {
            const e = Math.exp(-w * dt);
            const b = v + w * x;
            nx = (x + b * dt) * e;
            nv = (b - w * (x + b * dt)) * e;
        }
        if (Math.abs(nx) < valueThreshold && Math.abs(nv) < velocityThreshold) {
            finish();
            return;
        }
        value = nx;
        velocity = nv;
        const backwards = Math.sign(nv) === Math.sign(startOffset);
        const overshooting = Math.sign(nx) !== Math.sign(startOffset);
        if (overshooting && backwards && damping < 1) {
            damping = 1;
        } else if (!overshooting && (damping >= 1 || backwards)) {
            endRequested = true;
        }
    }
}
