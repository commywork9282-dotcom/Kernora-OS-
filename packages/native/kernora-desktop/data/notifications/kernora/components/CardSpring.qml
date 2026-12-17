/*
    SPDX-FileCopyrightText: 2025-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kernora.m3

NumberAnimation {
    readonly property list<real> settle: [0.0167, 0.0000, 0.0333, 0.0420, 0.0500, 0.1013, 0.0667, 0.1606, 0.0833, 0.2372, 0.1000, 0.3154, 0.1179, 0.3997, 0.1359, 0.4860, 0.1538, 0.5642, 0.1731, 0.6480, 0.1923, 0.7227, 0.2115, 0.7845, 0.2436, 0.8876, 0.2756, 0.9547, 0.3077, 0.9948, 0.3460, 1.0428, 0.3844, 1.0543, 0.4227, 1.0543, 0.4549, 1.0543, 0.4871, 1.0469, 0.5192, 1.0404, 0.5577, 1.0326, 0.5962, 1.0252, 0.6346, 1.0199, 0.6859, 1.0129, 0.7372, 1.0088, 0.7885, 1.0063, 0.8590, 1.0027, 0.9295, 1.0000, 1.0000, 1.0000]

    duration: Math.round((M3.classic ? 360 : 520) * M3.motionScale)
    easing.type: Easing.BezierSpline
    easing.bezierCurve: M3.classic ? [0.4, 0, 0.2, 1, 1, 1] : settle
}
