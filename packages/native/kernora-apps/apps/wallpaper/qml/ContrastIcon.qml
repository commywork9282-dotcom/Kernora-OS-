/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Shapes
import org.kernora.m3

Shape {
    id: icon

    property real size: 24

    width: size
    height: size
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        fillColor: M3.primaryContainer
        strokeColor: "transparent"
        scale: Qt.size(icon.size / 24, icon.size / 24)
        PathSvg {
            path: "M12,4C7,4 2.73,7.11 1,11.5C2.73,15.89 7,19 12,19s9.27,-3.11 11,-7.5C21.27,7.11 17,4 12,4zM12,16c-2.48,0 -4.5,-2.02 -4.5,-4.5S9.52,7 12,7s4.5,2.02 4.5,4.5S14.48,16 12,16z"
        }
    }
    ShapePath {
        fillColor: M3.primary
        strokeColor: "transparent"
        scale: Qt.size(icon.size / 24, icon.size / 24)
        PathSvg {
            path: "M12,11.5m-2.7,0a2.7,2.7 0,1 1,5.4 0a2.7,2.7 0,1 1,-5.4 0"
        }
    }
}
