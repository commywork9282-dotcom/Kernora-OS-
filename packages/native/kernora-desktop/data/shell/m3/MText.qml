/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

Text {
    id: root

    property string role: "bodyMedium"
    property real size: 0
    property real tracking: 0
    property int weight: 0

    font: size > 0 || tracking !== 0 || weight > 0 ? Qt.font({
        family: M3[role].family,
        weight: M3[role].weight,
        pixelSize: size > 0 ? size : M3[role].pixelSize,
        letterSpacing: tracking !== 0 ? tracking : M3[role].letterSpacing,
        variableAxes: weight > 0 ? Object.assign({}, M3[role].variableAxes, { "wght": weight }) : M3[role].variableAxes
    }) : M3[role]
    lineHeight: M3[role + "LineHeight"]
    lineHeightMode: Text.FixedHeight
    color: M3.surfaceContent
    textFormat: Text.PlainText
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
    renderType: Text.QtRendering

    Behavior on color {
        ColorAnimation {
            duration: M3.durationMedium1
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingStandard
        }
    }
}
