/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick

QtObject {
    id: shade

    readonly property color panel: M3.withAlpha(M3.dark ? M3.accent1_800 : M3.accent1_100, 0.5)
    readonly property color tile: M3.withAlpha(M3.dark ? M3.surfaceContainerLow : M3.surfaceBright, 0.54)
    readonly property color circle: M3.dark ? M3.withAlpha(M3.accent1_100, 0.15) : Qt.rgba(1, 1, 1, 0.32)
    readonly property color unavailable: M3.withAlpha(M3.surface, 0.18)
    readonly property color unavailableContent: M3.withAlpha(M3.surfaceVariantContent, 0.38)

    readonly property color base: M3.dark
        ? over(M3.withAlpha(M3.accent1_800, 0.32), M3.withAlpha(M3.surfaceDim, 0.32))
        : over(M3.withAlpha(M3.accent1_100, 0.56), M3.withAlpha(M3.surfaceBright, 0.56))
    readonly property color glass: over(base, Qt.rgba(0, 0, 0, M3.dark ? 0.64 : 0.32))
    readonly property color plate: over(panel, base)
    readonly property color sheet: over(panel, circle)
    readonly property color solid: M3.dark ? M3.accent2_800 : M3.accent2_200
    readonly property color ripple: M3.dark ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(0, 0, 0, 1)

    function overDim(fill: color, dim: real): color {
        if (dim <= 0 || fill.a <= dim) {
            return fill;
        }
        const alpha = 1 - (1 - fill.a) / (1 - dim);
        const gain = fill.a / alpha;
        return Qt.rgba(Math.min(1, fill.r * gain), Math.min(1, fill.g * gain), Math.min(1, fill.b * gain), alpha);
    }

    function over(top: color, below: color): color {
        const alpha = top.a + below.a * (1 - top.a);
        if (alpha <= 0) {
            return Qt.rgba(0, 0, 0, 0);
        }
        const mix = (a, b) => (a * top.a + b * below.a * (1 - top.a)) / alpha;
        return Qt.rgba(mix(top.r, below.r), mix(top.g, below.g), mix(top.b, below.b), alpha);
    }
}
