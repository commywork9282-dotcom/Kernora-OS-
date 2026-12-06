// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes

Shape {
    id: glyph

    property string path
    property real viewWidth: 20
    property real viewHeight: 20
    property color tint

    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        fillColor: glyph.tint
        strokeColor: "transparent"
        fillRule: ShapePath.OddEvenFill
        scale: Qt.size(glyph.width / glyph.viewWidth, glyph.height / glyph.viewHeight)
        PathSvg { path: glyph.path }
    }
}
