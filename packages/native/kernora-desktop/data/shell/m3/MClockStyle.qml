/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick

QtObject {
    readonly property var presets: [
        { weight: 800, width: 30 },
        { weight: 700, width: 55 },
        { weight: 600, width: 80 },
        { weight: 500, width: 100 },
        { weight: 400, width: 108 },
        { weight: 300, width: 116 },
        { weight: 200, width: 120 }
    ]
    readonly property int defaultPreset: 3
    readonly property int defaultTone: 75

    readonly property var colours: [
        { id: "GRAY", colour: "#b9b9b9", toneMin: 0, toneMax: 100 },
        { id: "RED", colour: "#ffa3a7", toneMin: 20, toneMax: 95 },
        { id: "ORANGE", colour: "#f7ac69", toneMin: 20, toneMax: 95 },
        { id: "YELLOW", colour: "#ffc951", toneMin: 50, toneMax: 95 },
        { id: "GREEN", colour: "#88d86a", toneMin: 20, toneMax: 99 },
        { id: "BLUE", colour: "#8ec8ff", toneMin: 20, toneMax: 95 },
        { id: "INDIGO", colour: "#b9aaff", toneMin: 10, toneMax: 95 },
        { id: "VIOLET", colour: "#f6a2ff", toneMin: 20, toneMax: 97 },
        { id: "TEAL", colour: "#40d9cf", toneMin: 20, toneMax: 99 }
    ]

    function linear(value: real): real {
        return value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4);
    }
    function gamma(value: real): real {
        const v = value <= 0.0031308 ? value * 12.92 : 1.055 * Math.pow(value, 1 / 2.4) - 0.055;
        return Math.max(0, Math.min(1, v));
    }
    function labF(t: real): real {
        return t > 216 / 24389 ? Math.cbrt(t) : (24389 / 27 * t + 16) / 116;
    }
    function labInverse(t: real): real {
        return t * t * t > 216 / 24389 ? t * t * t : (116 * t - 16) / (24389 / 27);
    }

    function blend(base: color, tone: real): color {
        const r = linear(base.r), g = linear(base.g), b = linear(base.b);
        const x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
        const y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        const z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
        const fx = labF(x), fy = labF(y), fz = labF(z);
        const a = 500 * (fx - fy);
        const bb = 200 * (fy - fz);
        const ny = (tone + 16) / 116;
        const nx = ny + a / 500;
        const nz = ny - bb / 200;
        const X = labInverse(nx) * 0.95047;
        const Y = labInverse(ny);
        const Z = labInverse(nz) * 1.08883;
        return Qt.rgba(gamma(3.2406 * X - 1.5372 * Y - 0.4986 * Z),
                       gamma(-0.9689 * X + 1.8758 * Y + 0.0415 * Z),
                       gamma(0.0557 * X - 0.2040 * Y + 1.0570 * Z), 1);
    }

    function find(id: string): var {
        return colours.find(c => c.id === id) || null;
    }

    function colour(id: string, progress: int, darkBackground: bool): color {
        const entry = find(id);
        if (!entry) {
            return darkBackground ? M3.lightScheme.primaryContainer : M3.lightScheme.secondary;
        }
        return blend(Qt.color(entry.colour), entry.toneMin + progress * (entry.toneMax - entry.toneMin) / 100);
    }
}
