/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Shapes

Item {
    id: chevron

    property color color: "#ffffff"

    width: 24
    height: 24

    Shape {
        width: 960
        height: 960
        scale: chevron.width / 960
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillColor: chevron.color
            PathSvg {
                path: "M472 480L332 340q-18 -18 -18 -44t18 -44q18 -18 44 -18t44 18l183 183q9 9 14 21t5 24q0 12 -5 24t-14 21L420 708q-18 18 -44 18t-44 -18q-18 -18 -18 -44t18 -44l140 -140Z"
            }
        }
    }
}
