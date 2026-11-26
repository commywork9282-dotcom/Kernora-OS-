/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick

QtObject {
    readonly property var faces: ["flex", "overlap", "bignum", "handwritten", "calligraphy", "inflate", "weather", "growth", "metro"]
    readonly property string fontFolder: "file:///usr/share/kernora/clock-fonts/"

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

    function validFace(face: string): string {
        return faces.indexOf(face) >= 0 ? face : "flex";
    }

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

    function blend(base: color, tone: real, turn: real): color {
        const r = linear(base.r), g = linear(base.g), b = linear(base.b);
        const x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
        const y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        const z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
        const fx = labF(x), fy = labF(y), fz = labF(z);
        const angle = (turn || 0) * Math.PI / 180;
        const a0 = 500 * (fx - fy);
        const b0 = 200 * (fy - fz);
        const a = a0 * Math.cos(angle) - b0 * Math.sin(angle);
        const bb = a0 * Math.sin(angle) + b0 * Math.cos(angle);
        const ny = (Math.max(0, Math.min(100, tone)) + 16) / 116;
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
        return palette(id, progress, darkBackground).main;
    }

    function palette(id: string, progress: int, darkBackground: bool): var {
        const entry = find(id);
        if (!entry) {
            return darkBackground ? {
                main: M3.accent1_100,
                front: M3.accent1_50,
                back: M3.accent1_200,
                hand: M3.accent3_200,
                needle: M3.neutral1_50,
                second: M3.accent1_300,
                lanes: [M3.accent1_100, M3.accent1_300, M3.accent1_600],
                fills: [M3.accent1_700, M3.accent1_100, M3.accent3_200, M3.accent2_600],
                outlines: [M3.accent1_100, M3.accent1_700, M3.accent3_700, M3.accent2_100]
            } : {
                main: M3.accent2_600,
                front: M3.accent1_700,
                back: M3.accent1_500,
                hand: M3.accent3_600,
                needle: M3.neutral1_900,
                second: M3.accent1_500,
                lanes: [M3.accent1_300, M3.accent1_500, M3.accent1_800],
                fills: [M3.accent1_700, M3.accent1_100, M3.accent3_500, M3.accent2_600],
                outlines: [M3.accent1_100, M3.accent1_700, M3.accent3_800, M3.accent2_100]
            };
        }
        const base = Qt.color(entry.colour);
        const tone = entry.toneMin + progress * (entry.toneMax - entry.toneMin) / 100;
        const at = t => blend(base, t, 0);
        const light = at(Math.min(97, tone + 18));
        const deep = at(Math.max(12, tone - 38));
        const middle = at(Math.max(20, tone - 18));
        const main = at(tone);
        return {
            main: main,
            front: light,
            back: main,
            hand: blend(base, Math.max(45, Math.min(85, tone)), 40),
            needle: at(Math.min(98, tone + 22)),
            second: middle,
            lanes: [light, middle, deep],
            fills: [deep, light, main, middle],
            outlines: [light, deep, deep, light]
        };
    }

    function weather(temperature: var, code: var, day: var, stamp: var): var {
        const seconds = Number(stamp);
        if (temperature === undefined || temperature === null || String(temperature) === "" || !(seconds > 0)
            || Date.now() / 1000 - seconds > 12 * 3600) {
            return null;
        }
        const value = Number(code);
        const daylight = Number(day) === 1;
        let kind = "cloudy";
        if (value === 0) {
            kind = "clear";
        } else if (value === 1 || value === 2) {
            kind = "partly";
        } else if (value === 45 || value === 48) {
            kind = "fog";
        } else if ((value >= 71 && value <= 77) || value === 85 || value === 86) {
            kind = "snow";
        } else if (value >= 95) {
            kind = "storm";
        } else if (value >= 51) {
            kind = "rain";
        }
        const icons = {
            clear: daylight ? "weather-clear" : "weather-clear-night",
            partly: daylight ? "weather-few-clouds" : "weather-few-clouds-night",
            fog: "weather-fog",
            rain: "weather-showers",
            snow: "weather-snow",
            storm: "weather-storm",
            cloudy: "weather-clouds"
        };
        return { degrees: Math.round(Number(temperature)) + "°", icon: icons[kind] };
    }
}
