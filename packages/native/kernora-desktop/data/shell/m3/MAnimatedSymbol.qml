/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import "QsSymbols.js" as Library

Item {
    id: root

    property string symbol: ""
    property bool on: false
    property string mode: on ? "on" : "off"
    property color color: M3.surfaceContent
    property real size: 24

    readonly property color ink: Qt.rgba(color.r, color.g, color.b, 1)
    readonly property size canvas: Qt.size(Math.ceil(size * Screen.devicePixelRatio) * 2, Math.ceil(size * Screen.devicePixelRatio) * 2)
    readonly property bool available: Library.symbols[symbol] !== undefined
    readonly property var current: available ? Library.symbols[symbol][phase] : null
    property string phase: phaseFor(symbol, mode)
    property real time: current ? current.duration : 0
    readonly property bool endless: current ? current.timeline.some(step => step.loop === true) : false
    readonly property bool shown: visible && Window.visibility !== Window.Hidden
    readonly property bool cycling: M3.classic && endless && visible && M3.motionScale > 0
    property bool still: false

    implicitWidth: size
    implicitHeight: size

    onModeChanged: {
        if (M3.classic || shown) {
            play();
        } else {
            settle();
        }
    }
    onSymbolChanged: settle()
    onShownChanged: {
        if (!M3.classic) {
            settle();
        }
    }
    Component.onCompleted: settle()
    onCyclingChanged: {
        if (cycling) {
            play();
        } else if (endless && M3.classic) {
            clock.stop();
        }
    }

    function phaseFor(name: string, wanted: string): string {
        const entry = Library.symbols[name];
        return entry && entry[wanted] !== undefined ? wanted : wanted === "off" ? "off" : "on";
    }

    function settle(): void {
        const entry = Library.symbols[symbol];
        clock.stop();
        phase = phaseFor(symbol, mode);
        time = entry ? entry[phase].duration : 0;
        still = !M3.classic && endless;
        if (cycling) {
            play();
        }
    }

    function play(): void {
        clock.stop();
        phase = phaseFor(symbol, mode);
        still = false;
        if (!current) {
            return;
        }
        if (M3.motionScale <= 0) {
            time = endless && M3.classic ? 0 : current.duration;
            still = !M3.classic && endless;
            return;
        }
        if (endless) {
            clock.from = 0;
            clock.to = 3600000;
            clock.duration = Math.round(3600000 * M3.motionScale);
            clock.restart();
            return;
        }
        clock.from = 0;
        clock.to = current.duration;
        clock.duration = Math.max(1, Math.round(current.duration * M3.motionScale));
        clock.restart();
    }

    NumberAnimation {
        id: clock
        target: root
        property: "time"
    }

    function bezier(easing: var, x: real): real {
        if (x <= 0) {
            return 0;
        }
        if (x >= 1) {
            return 1;
        }
        const [x1, y1, x2, y2] = easing;
        let low = 0;
        let high = 1;
        let t = x;
        for (let i = 0; i < 24; ++i) {
            const u = 1 - t;
            const value = 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t;
            if (Math.abs(value - x) < 0.0005) {
                break;
            }
            if (value < x) {
                low = t;
            } else {
                high = t;
            }
            t = (low + high) / 2;
        }
        const u = 1 - t;
        return 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t;
    }

    function animated(target: string, property: string, fallback: var): var {
        if (!current) {
            return fallback;
        }
        let value = fallback;
        let first = true;
        for (const step of current.timeline) {
            if (step.target !== target || step.property !== property) {
                continue;
            }
            if (still) {
                value = step.to;
                continue;
            }
            if (time < step.start) {
                if (first) {
                    value = step.from;
                }
                first = false;
                continue;
            }
            first = false;
            let part = step.duration > 0 ? (time - step.start) / step.duration : 1;
            if (step.loop) {
                part %= 2;
                part = part > 1 ? 2 - part : part;
            }
            const progress = bezier(step.easing, part);
            if (Array.isArray(step.from)) {
                value = step.from.map((a, i) => a + (step.to[i] - a) * progress);
            } else {
                value = step.from + (step.to - step.from) * progress;
            }
        }
        return value;
    }

    function pathString(node: var): string {
        const numbers = animated(node.name, "pathData", node.numbers);
        let text = "";
        for (let i = 0; i < node.parts.length; ++i) {
            text += node.parts[i];
            if (i < numbers.length) {
                text += String(numbers[i]);
            }
        }
        return text;
    }

    function groupMatrix(group: var): var {
        const px = group.pivotX;
        const py = group.pivotY;
        const rotation = animated(group.name, "rotation", group.rotation) * Math.PI / 180;
        const sx = animated(group.name, "scaleX", group.scaleX);
        const sy = animated(group.name, "scaleY", group.scaleY);
        const tx = animated(group.name, "translateX", group.translateX);
        const ty = animated(group.name, "translateY", group.translateY);
        const cos = Math.cos(rotation);
        const sin = Math.sin(rotation);
        const a = cos * sx;
        const b = sin * sx;
        const c = -sin * sy;
        const d = cos * sy;
        return [a, b, c, d, tx + px - (a * px + c * py), ty + py - (b * px + d * py)];
    }

    function multiply(m: var, n: var): var {
        return [m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1],
                m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
                m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5]];
    }

    function chainMatrix(chain: var): var {
        const scale = root.size / (current ? current.viewport[0] : 24);
        let matrix = [scale, 0, 0, scale, 0, 0];
        if (!current) {
            return matrix;
        }
        for (const name of chain) {
            const group = current.groups.find(entry => entry.name === name);
            if (group) {
                matrix = multiply(matrix, groupMatrix(group));
            }
        }
        return matrix;
    }

    function toMatrix4(m: var): matrix4x4 {
        return Qt.matrix4x4(m[0], m[2], 0, m[4], m[1], m[3], 0, m[5], 0, 0, 1, 0, 0, 0, 0, 1);
    }

    component Glyph: Shape {
        id: glyph
        required property var node
        property color tint: root.ink
        property bool solid: false
        width: root.size
        height: root.size
        preferredRendererType: Shape.CurveRenderer
        transform: Matrix4x4 {
            matrix: root.time >= 0 && glyph.node ? root.toMatrix4(root.chainMatrix(glyph.node.chain)) : Qt.matrix4x4()
        }
        ShapePath {
            fillColor: glyph.solid || glyph.node.fill === undefined || glyph.node.fill
                ? Qt.rgba(glyph.tint.r, glyph.tint.g, glyph.tint.b, glyph.tint.a * (glyph.solid ? 1 : root.time >= 0 ? root.animated(glyph.node.name, "fillAlpha", glyph.node.fillAlpha) : 1))
                : "transparent"
            strokeColor: !glyph.solid && glyph.node.stroke
                ? Qt.rgba(glyph.tint.r, glyph.tint.g, glyph.tint.b, glyph.tint.a * root.animated(glyph.node.name, "strokeAlpha", glyph.node.strokeAlpha))
                : "transparent"
            strokeWidth: !glyph.solid && glyph.node.stroke && root.time >= 0 ? root.animated(glyph.node.name, "strokeWidth", glyph.node.strokeWidth) : -1
            capStyle: glyph.node.cap === "round" ? ShapePath.RoundCap : glyph.node.cap === "square" ? ShapePath.SquareCap : ShapePath.FlatCap
            fillRule: glyph.node.evenOdd ? ShapePath.OddEvenFill : ShapePath.WindingFill
            PathSvg {
                path: root.time >= 0 ? root.pathString(glyph.node) : ""
            }
        }
    }

    Item {
        width: root.size
        height: root.size
        opacity: root.color.a
        layer.enabled: root.available
        layer.smooth: true
        layer.textureSize: root.canvas

        Repeater {
            model: root.current ? root.current.paths : []
            delegate: Item {
                id: slot
                required property var modelData
                readonly property var clipNode: modelData.clip ? root.current.clips.find(entry => entry.name === modelData.clip) : null
                width: root.size
                height: root.size

                Glyph {
                    id: content
                    node: slot.modelData
                    visible: !slot.clipNode
                }

                Item {
                    anchors.fill: parent
                    visible: !!slot.clipNode
                    layer.enabled: !!slot.clipNode
                    layer.textureSize: root.canvas
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: mask
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1.0
                    }
                    Glyph {
                        node: slot.modelData
                    }
                }
                Item {
                    id: mask
                    anchors.fill: parent
                    visible: false
                    layer.enabled: !!slot.clipNode
                    layer.textureSize: root.canvas
                    Loader {
                        active: !!slot.clipNode
                        sourceComponent: Glyph {
                            node: slot.clipNode
                            tint: "white"
                            solid: true
                        }
                    }
                }
            }
        }
    }
}
