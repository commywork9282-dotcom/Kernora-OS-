/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes

Item {
    id: clock

    property string face: "flex"
    property date now: new Date()
    property bool ticking: true
    property bool large: true
    property real fontSize: large ? 150 : 86
    property int preset: MClockStyle.defaultPreset
    property bool round: true
    property string colourId: "default"
    property int tone: MClockStyle.defaultTone
    property bool darkBackground: true
    property var weather: null
    property bool mono: false
    property color cut: "transparent"
    property color colour: tones.main
    property bool use24: Qt.locale().timeFormat(Locale.ShortFormat).indexOf("H") >= 0

    readonly property var tones: MClockStyle.palette(colourId, tone, darkBackground)
    readonly property string kind: MClockStyle.validFace(face)
    readonly property bool fills: kind === "weather" && large
    readonly property string hours: Qt.formatTime(now, use24 ? "HH" : "hh")
    readonly property string minutes: Qt.formatTime(now, "mm")
    readonly property string digits: hours + minutes
    readonly property string line: Qt.formatTime(now, use24 ? "HH:mm" : "h:mm")

    function tint(value: color): color {
        return mono ? colour : value;
    }

    implicitWidth: body.item ? body.item.implicitWidth : 0
    implicitHeight: body.item ? body.item.implicitHeight : 0

    Timer {
        interval: 1000
        running: clock.ticking && clock.visible
        repeat: true
        onTriggered: clock.now = new Date()
    }

    FontLoader {
        id: brushFont
        source: clock.kind === "handwritten" ? MClockStyle.fontFolder + "NanumBrushScript-Regular.ttf" : ""
    }
    FontLoader {
        id: bodoniFont
        source: clock.kind === "calligraphy" ? MClockStyle.fontFolder + "DMSerifDisplay-Regular.ttf" : ""
    }
    FontLoader {
        id: fatFont
        source: clock.kind === "growth" ? MClockStyle.fontFolder + "AbrilFatface-Regular.ttf" : ""
    }
    FontLoader {
        id: bubbleFont
        source: clock.kind === "inflate" ? MClockStyle.fontFolder + "Modak-Regular.ttf" : ""
    }

    Loader {
        id: body
        anchors.fill: parent
        sourceComponent: {
            switch (clock.kind) {
            case "overlap":
                return clock.large ? overlapFace : flexFace;
            case "bignum":
                return clock.large ? bignumFace : flexFace;
            case "handwritten":
            case "calligraphy":
            case "growth":
                return linesFace;
            case "inflate":
                return clock.large ? inflateFace : linesFace;
            case "weather":
                return clock.large ? weatherFace : flexFace;
            case "metro":
                return metroFace;
            }
            return flexFace;
        }
    }

    component Measure: TextMetrics {
        text: "0123456789"
    }

    Component {
        id: flexFace

        Item {
            id: flex

            readonly property var axes: clock.kind === "overlap" ? { weight: 1000, width: 100 }
                : MClockStyle.presets[Math.max(0, Math.min(MClockStyle.presets.length - 1, clock.preset))]
            readonly property bool rounded: clock.kind === "flex" ? clock.round : clock.kind !== "overlap"
            readonly property real cellWidth: Math.max(1, zero.advanceWidth)
            readonly property real cellHeight: clock.fontSize * 147.25 / 150
            readonly property real buffer: 8 * clock.fontSize / 150

            implicitWidth: clock.large ? cellWidth * 2 : single.implicitWidth
            implicitHeight: clock.large ? cellHeight * 2 + buffer : single.implicitHeight

            Text {
                id: probe
                visible: false
                text: "0"
                font.family: M3.typeface
                font.pixelSize: Math.max(1, Math.round(clock.fontSize))
                font.variableAxes: { "wght": flex.axes.weight, "wdth": flex.axes.width, "ROND": flex.rounded ? 100 : 0, "slnt": 0 }
                font.features: { "tnum": 1 }
            }
            TextMetrics {
                id: zero
                font: probe.font
                text: "0"
            }

            Repeater {
                model: clock.large ? 4 : 0

                delegate: Text {
                    required property int index
                    readonly property int column: index % 2
                    readonly property int row: Math.floor(index / 2)

                    x: column * flex.cellWidth + (flex.cellWidth - implicitWidth) / 2
                    y: row * (flex.cellHeight + flex.buffer) + (flex.cellHeight - implicitHeight) / 2
                    text: clock.digits.charAt(index)
                    color: clock.colour
                    font: probe.font
                    renderType: Text.QtRendering
                }
            }
            Text {
                id: single
                visible: !clock.large
                text: clock.line
                color: clock.colour
                font: probe.font
                renderType: Text.QtRendering
            }
        }
    }

    Component {
        id: overlapFace

        Item {
            id: overlap

            readonly property real size: clock.fontSize * 1.12
            readonly property rect tight: measure.tightBoundingRect
            readonly property real digitWidth: Math.max(1, zero.advanceWidth)
            readonly property real stepX: digitWidth * 0.82
            readonly property real stepY: tight.height * 0.86
            readonly property real gap: Math.max(1, clock.fontSize * 0.02)

            implicitWidth: digitWidth + stepX
            implicitHeight: tight.height + stepY

            Text {
                id: probe
                visible: false
                text: "0"
                font.family: M3.typeface
                font.pixelSize: Math.max(1, Math.round(overlap.size))
                font.variableAxes: { "wght": 1000, "wdth": 100, "ROND": 0 }
                font.features: { "tnum": 1 }
            }
            Measure {
                id: measure
                font: probe.font
            }
            TextMetrics {
                id: zero
                font: probe.font
                text: "0"
            }

            component Digit: Text {
                property int slot
                property real shiftX: 0
                property real shiftY: 0

                x: (slot % 2) * overlap.stepX + (overlap.digitWidth - implicitWidth) / 2 + shiftX
                y: Math.floor(slot / 2) * overlap.stepY - baselineOffset - overlap.tight.y + shiftY
                text: clock.digits.charAt(slot)
                font: probe.font
                renderType: Text.QtRendering
            }

            Item {
                id: backs
                width: overlap.width
                height: overlap.height
                visible: false
                layer.enabled: true

                Digit {
                    slot: 1
                    color: clock.tint(clock.tones.back)
                }
                Digit {
                    slot: 2
                    color: clock.tint(clock.tones.back)
                }
            }

            Item {
                id: cutout
                width: overlap.width
                height: overlap.height
                visible: false
                layer.enabled: true

                Repeater {
                    model: 18

                    delegate: Digit {
                        required property int index
                        readonly property int ring: index % 9
                        readonly property real angle: ring * Math.PI / 4

                        slot: index < 9 ? 0 : 3
                        shiftX: ring === 8 ? 0 : Math.cos(angle) * overlap.gap
                        shiftY: ring === 8 ? 0 : Math.sin(angle) * overlap.gap
                        color: "black"
                    }
                }
            }

            MultiEffect {
                anchors.fill: parent
                source: backs
                maskEnabled: true
                maskInverted: true
                maskSource: cutout
                maskThresholdMin: 0.4
                maskSpreadAtMin: 0.2
            }

            Digit {
                slot: 0
                color: clock.tint(clock.tones.front)
            }
            Digit {
                slot: 3
                color: clock.tint(clock.tones.front)
            }
        }
    }

    Component {
        id: linesFace

        Item {
            id: lines

            readonly property string family: clock.kind === "handwritten" ? brushFont.name
                : clock.kind === "calligraphy" ? bodoniFont.name
                : clock.kind === "growth" ? fatFont.name
                : clock.kind === "inflate" ? bubbleFont.name : M3.typeface
            readonly property real target: clock.kind === "calligraphy" ? 1.28 : clock.kind === "growth" ? 1.06 : 1.12
            readonly property real squeeze: clock.kind === "calligraphy" ? 0.86 : clock.kind === "growth" ? 0.72 : 1
            readonly property real thicken: clock.kind === "handwritten" ? Math.max(1, clock.fontSize * 0.012) : 0
            readonly property real slant: clock.kind === "handwritten" && clock.large ? 0.2 : 0
            readonly property real gap: clock.kind === "calligraphy" ? -0.14 : clock.kind === "handwritten" ? -0.06 : 0.0
            readonly property real ratio: Math.max(0.05, base.tightBoundingRect.height / 100)
            readonly property real size: (clock.large ? clock.fontSize * target : clock.fontSize * (clock.kind === "handwritten" ? 0.82 : 0.62)) / ratio
            readonly property rect tight: measure.tightBoundingRect
            readonly property real rowWidth: Math.max(top.implicitWidth, bottom.implicitWidth) * squeeze

            implicitWidth: clock.large ? rowWidth + slant * implicitHeight : single.implicitWidth * squeeze
            implicitHeight: clock.large ? tight.height * (2 + gap) : tight.height

            transform: Matrix4x4 {
                matrix: Qt.matrix4x4(1, -lines.slant, 0, lines.slant * lines.implicitHeight / 2,
                                     0, 1, 0, 0,
                                     0, 0, 1, 0,
                                     0, 0, 0, 1)
            }

            Text {
                id: probe
                visible: false
                text: "0"
                font.family: lines.family
                font.pixelSize: 100
            }
            TextMetrics {
                id: base
                font: probe.font
                text: "0123456789"
            }
            Text {
                id: sized
                visible: false
                text: "0"
                font.family: lines.family
                font.pixelSize: Math.max(1, Math.round(lines.size))
            }
            Measure {
                id: measure
                font: sized.font
            }

            component Line: Text {
                id: lineText

                property int row

                visible: clock.large
                x: (lines.width - implicitWidth) / 2
                y: row * lines.tight.height * (1 + lines.gap) - baselineOffset - lines.tight.y
                color: clock.colour
                font: sized.font
                renderType: Text.QtRendering
                transform: Scale {
                    origin.x: lineText.implicitWidth / 2
                    xScale: lines.squeeze
                }

                Repeater {
                    model: lines.thicken > 0 ? 4 : 0

                    delegate: Text {
                        required property int index

                        x: (index % 2 === 0 ? 1 : -1) * lines.thicken * (index < 2 ? 1 : 0)
                        y: (index % 2 === 0 ? 1 : -1) * lines.thicken * (index >= 2 ? 1 : 0)
                        text: lineText.text
                        color: lineText.color
                        font: lineText.font
                        renderType: Text.QtRendering
                    }
                }
            }

            Line {
                id: top
                row: 0
                text: clock.hours
            }
            Line {
                id: bottom
                row: 1
                text: clock.minutes
            }
            Text {
                id: single
                visible: !clock.large
                x: (lines.width - implicitWidth) / 2
                y: -baselineOffset - lines.tight.y
                text: clock.line
                color: clock.colour
                font: sized.font
                renderType: Text.QtRendering
                transform: Scale {
                    origin.x: single.implicitWidth / 2
                    xScale: lines.squeeze
                }
            }
        }
    }

    Component {
        id: inflateFace

        Item {
            id: inflate

            readonly property real ratio: Math.max(0.05, base.tightBoundingRect.height / 100)
            readonly property real size: clock.fontSize * 0.82 / ratio
            readonly property rect tight: measure.tightBoundingRect
            readonly property real digitWidth: Math.max(1, zero.advanceWidth)
            readonly property real stepX: digitWidth * 0.9
            readonly property real stepY: tight.height * 0.86
            readonly property real outline: Math.max(1, clock.fontSize * 0.022)

            implicitWidth: digitWidth + stepX
            implicitHeight: tight.height + stepY

            Text {
                id: probe
                visible: false
                text: "0"
                font.family: bubbleFont.name
                font.pixelSize: 100
            }
            TextMetrics {
                id: base
                font: probe.font
                text: "0123456789"
            }
            Text {
                id: sized
                visible: false
                text: "0"
                font.family: bubbleFont.name
                font.pixelSize: Math.max(1, Math.round(inflate.size))
            }
            Measure {
                id: measure
                font: sized.font
            }
            TextMetrics {
                id: zero
                font: sized.font
                text: "0"
            }

            Repeater {
                model: 4

                delegate: Item {
                    id: bubble

                    required property int index
                    readonly property int column: index % 2
                    readonly property int row: Math.floor(index / 2)
                    readonly property string glyph: clock.digits.charAt(index)

                    z: index
                    x: column * inflate.stepX
                    y: row * inflate.stepY
                    width: inflate.digitWidth
                    height: inflate.tight.height

                    Repeater {
                        model: 8

                        delegate: Text {
                            required property int index
                            readonly property real angle: index * Math.PI / 4

                            x: (inflate.digitWidth - implicitWidth) / 2 + Math.cos(angle) * inflate.outline
                            y: -baselineOffset - inflate.tight.y + Math.sin(angle) * inflate.outline
                            text: bubble.glyph
                            color: clock.mono ? clock.cut : clock.tones.outlines[bubble.index]
                            font: sized.font
                            renderType: Text.QtRendering
                        }
                    }
                    Text {
                        x: (inflate.digitWidth - implicitWidth) / 2
                        y: -baselineOffset - inflate.tight.y
                        text: bubble.glyph
                        color: clock.tint(clock.tones.fills[bubble.index])
                        font: sized.font
                        renderType: Text.QtRendering
                    }
                }
            }
        }
    }

    Component {
        id: bignumFace

        Item {
            id: dial

            readonly property real unit: clock.fontSize
            readonly property real size: unit * 1.85
            readonly property real centre: size / 2
            readonly property real minutesNow: clock.now.getMinutes() + clock.now.getSeconds() / 60
            readonly property real hoursNow: clock.now.getHours() % 12 + minutesNow / 60

            implicitWidth: size
            implicitHeight: size

            Text {
                id: probe
                visible: false
                text: "0"
                font.family: M3.typeface
                font.pixelSize: Math.max(1, Math.round(dial.unit * 0.74))
                font.variableAxes: { "wght": 800, "wdth": 100, "ROND": 0 }
            }
            Measure {
                id: measure
                font: probe.font
            }

            Repeater {
                model: [
                    { text: "12", x: 0, y: -0.52 },
                    { text: "3", x: 0.57, y: 0.03 },
                    { text: "6", x: 0, y: 0.47 },
                    { text: "9", x: -0.58, y: 0 }
                ]

                delegate: Text {
                    required property var modelData

                    x: dial.centre + modelData.x * dial.unit - implicitWidth / 2
                    y: dial.centre + modelData.y * dial.unit - baselineOffset - measure.tightBoundingRect.y - measure.tightBoundingRect.height / 2
                    text: modelData.text
                    color: clock.colour
                    font: probe.font
                    renderType: Text.QtRendering
                }
            }

            component Hand: Rectangle {
                id: hand

                property real angle
                property real length

                x: dial.centre - width / 2
                y: dial.centre - length + width / 2
                height: length
                radius: width / 2
                antialiasing: true
                transform: Rotation {
                    origin.x: hand.width / 2
                    origin.y: hand.length - hand.width / 2
                    angle: hand.angle
                }
            }

            Hand {
                width: dial.unit * 0.13
                length: dial.unit * 0.52
                angle: dial.hoursNow * 30
                color: clock.tint(clock.tones.hand)
            }
            Hand {
                width: Math.max(1.5, dial.unit * 0.028)
                length: dial.unit * 0.87
                angle: dial.minutesNow * 6
                color: clock.tint(clock.tones.needle)
            }
            Hand {
                visible: !clock.mono && clock.ticking
                width: Math.max(1, dial.unit * 0.012)
                length: dial.unit * 0.9
                angle: clock.now.getSeconds() * 6
                color: clock.tones.second
            }
        }
    }

    Component {
        id: weatherFace

        Item {
            id: board

            readonly property real timeSize: clock.fontSize * 0.36
            readonly property real dateSize: clock.fontSize * 0.42
            readonly property bool hasWeather: !!clock.weather

            Text {
                id: time
                text: Qt.formatTime(clock.now, clock.use24 ? "HH mm" : "hh mm")
                color: clock.colour
                font.family: M3.typeface
                font.pixelSize: Math.max(1, Math.round(board.timeSize))
                renderType: Text.QtRendering
            }

            Item {
                id: dateBox
                y: time.height + Math.max(board.dateSize * 0.3, Math.min(board.dateSize * 1.7, board.height - time.height - height))
                width: date.implicitHeight
                height: date.implicitWidth

                Text {
                    id: date
                    y: parent.height
                    rotation: -90
                    transformOrigin: Item.TopLeft
                    text: clock.now.toLocaleDateString(Qt.locale(), "ddd MMM d").toUpperCase().replace(/\./g, "")
                    color: clock.colour
                    font.family: M3.typeface
                    font.pixelSize: Math.max(1, Math.round(board.dateSize))
                    renderType: Text.QtRendering
                }
            }

            MIcon {
                visible: board.hasWeather
                x: dateBox.width + board.dateSize * 0.25
                y: dateBox.y + board.dateSize * 0.1
                size: Math.round(board.dateSize * 1.05)
                source: board.hasWeather ? clock.weather.icon : ""
                color: clock.colour
            }

            Item {
                visible: board.hasWeather
                x: board.width - width
                y: Math.min(board.height - height, dateBox.y + dateBox.height - height * 0.2)
                width: degrees.implicitHeight
                height: degrees.implicitWidth

                Text {
                    id: degrees
                    y: parent.height
                    rotation: -90
                    transformOrigin: Item.TopLeft
                    text: board.hasWeather ? clock.weather.degrees : ""
                    color: clock.colour
                    font.family: M3.typeface
                    font.pixelSize: Math.max(1, Math.round(board.dateSize))
                    renderType: Text.QtRendering
                }
            }
        }
    }

    Component {
        id: metroFace

        Item {
            id: metro

            readonly property real glyph: clock.large ? clock.fontSize * 1.176 : clock.fontSize * 0.93
            readonly property real cell: 0.5714
            readonly property real stroke: 0.15
            readonly property real columnGap: 0.045
            readonly property real rowGap: 0.05
            readonly property real letterGap: 0.11
            readonly property string shown: clock.large ? clock.digits
                : (clock.hours.charAt(0) === "0" ? clock.hours.slice(1) : clock.hours) + clock.minutes
            readonly property var colours: clock.tones.lanes.map(c => clock.tint(c))

            function widthOf(digit: string): real {
                return digit === "1" ? 2 * (cell / 2) - stroke : cell;
            }

            readonly property real lineWidth: {
                let total = 0;
                for (let i = 0; i < shown.length; ++i) {
                    total += widthOf(shown.charAt(i)) + (i > 0 ? letterGap : 0);
                }
                return total;
            }

            implicitWidth: (clock.large ? 2 * cell + columnGap : lineWidth) * glyph
            implicitHeight: (clock.large ? 2 + rowGap : 1) * glyph

            readonly property var paths: {
                const out = [["", "", ""], ["", "", ""]];
                const g = glyph;
                const W = cell;
                const S = stroke;
                const R = W / 2;
                const cx = W / 2;
                const e = 0.6 / Math.max(1, g);
                const L = 0;
                const M = 1;
                const D = 2;
                let ox = 0;
                let oy = 0;
                let layer = 0;
                const f = v => v.toFixed(2);
                const pt = (x, y) => f(ox + x * g) + " " + f(oy + y * g);
                const poly = (points, tone) => {
                    let area = 0;
                    for (let i = 0; i < points.length; ++i) {
                        const a = points[i];
                        const b = points[(i + 1) % points.length];
                        area += a[0] * b[1] - b[0] * a[1];
                    }
                    const list = area < 0 ? points.slice().reverse() : points;
                    out[layer][tone] += "M " + list.map(p => pt(p[0], p[1])).join(" L ") + " Z ";
                };
                const V = (x, y0, y1, left, right) => {
                    poly([[x, y0 - e], [x + S / 2 + e / 2, y0 - e], [x + S / 2 + e / 2, y1 + e], [x, y1 + e]], left);
                    poly([[x + S / 2 - e / 2, y0 - e], [x + S, y0 - e], [x + S, y1 + e], [x + S / 2 - e / 2, y1 + e]], right);
                };
                const H = (y, x0, x1, top, bottom) => {
                    poly([[x0 - e, y], [x1 + e, y], [x1 + e, y + S / 2 + e / 2], [x0 - e, y + S / 2 + e / 2]], top);
                    poly([[x0 - e, y + S / 2 - e / 2], [x1 + e, y + S / 2 - e / 2], [x1 + e, y + S], [x0 - e, y + S]], bottom);
                };
                const sector = (cx0, cy0, inner, outer, a0, a1, tone) => {
                    const t0 = a0 * Math.PI / 180;
                    const t1 = a1 * Math.PI / 180;
                    const at = (r, t) => pt(cx0 + r * Math.cos(t), cy0 + r * Math.sin(t));
                    const big = a1 - a0 > 180 ? 1 : 0;
                    out[layer][tone] += "M " + at(outer, t0) + " A " + f(outer * g) + " " + f(outer * g) + " 0 " + big + " 1 " + at(outer, t1)
                        + " L " + at(inner, t1) + " A " + f(inner * g) + " " + f(inner * g) + " 0 " + big + " 0 " + at(inner, t0) + " Z ";
                };
                const A = (cx0, cy0, a0, a1, outerTone, innerTone) => {
                    const pad = e / (R - S / 2) * 180 / Math.PI;
                    sector(cx0, cy0, R - S / 2 - e / 2, R, a0 - pad, a1 + pad, outerTone);
                    sector(cx0, cy0, R - S, R - S / 2 + e / 2, a0 - pad, a1 + pad, innerTone);
                };
                const lanePoly = (x0, y0, dx, dy, nx, ny, o0, o1, startY, endY, perpendicularStart, tone) => {
                    const corner = (o, toY, base) => {
                        const px = x0 + nx * o;
                        const py = y0 + ny * o;
                        if (!base) {
                            const t = (toY - py) / dy;
                            return [px + dx * t, py + dy * t];
                        }
                        return [px, py];
                    };
                    const a = perpendicularStart ? corner(o0, 0, true) : corner(o0, startY, false);
                    const b = perpendicularStart ? corner(o1, 0, true) : corner(o1, startY, false);
                    const c = corner(o1, endY, false);
                    const d = corner(o0, endY, false);
                    poly([[a[0] - dx * e, a[1] - dy * e], [b[0] - dx * e, b[1] - dy * e], [c[0] + dx * e, c[1] + dy * e], [d[0] + dx * e, d[1] + dy * e]], tone);
                };
                const Diagonal = (x0, y0, angle, startY, endY, perpendicularStart, outerTone, innerTone) => {
                    const t = angle * Math.PI / 180;
                    const dx = -Math.sin(t);
                    const dy = Math.cos(t);
                    const nx = Math.cos(t);
                    const ny = Math.sin(t);
                    lanePoly(x0, y0, dx, dy, nx, ny, -e / 2, S / 2, startY, endY, perpendicularStart, outerTone);
                    lanePoly(x0, y0, dx, dy, nx, ny, -S / 2, e / 2, startY, endY, perpendicularStart, innerTone);
                };

                const draw = digit => {
                    layer = 0;
                    switch (digit) {
                    case "0":
                        V(0, R, 1 - R, D, L);
                        V(W - S, R, 1 - R, D, L);
                        A(cx, R, 180, 270, M, L);
                        A(cx, R, 270, 360, M, L);
                        A(cx, 1 - R, 0, 90, L, D);
                        A(cx, 1 - R, 90, 180, L, D);
                        break;
                    case "1":
                        V(R - S, 0, (1 - S) / 2, L, D);
                        V(R - S, (1 - S) / 2, 1 - S, D, L);
                        H(1 - S, 0, R - S / 2, L, M);
                        H(1 - S, R - S / 2, 2 * R - S, M, L);
                        layer = 1;
                        A(0, 0, 0, 45, D, L);
                        A(0, 0, 45, 90, L, D);
                        break;
                    case "2": {
                        const bend = 39;
                        const rc = R - S / 2;
                        const t = bend * Math.PI / 180;
                        A(cx, R, 180, 270, M, L);
                        A(cx, R, 270, 360, L, D);
                        A(cx, R, 0, bend, D, L);
                        Diagonal(cx + rc * Math.cos(t), R + rc * Math.sin(t), bend, 0, 1 - S, true, M, L);
                        H(1 - S, 0, cx, L, M);
                        H(1 - S, cx, W, M, L);
                        break;
                    }
                    case "3":
                        A(cx, R, 180, 270, M, L);
                        A(cx, R, 270, 360, D, L);
                        A(cx, R, 0, 90, L, M);
                        layer = 1;
                        A(cx, 1 - R, 270, 360, L, D);
                        A(cx, 1 - R, 0, 90, M, L);
                        A(cx, 1 - R, 90, 180, L, M);
                        break;
                    case "4": {
                        const bar = 0.62;
                        const slant = 23.7;
                        const half = S / (2 * Math.cos(slant * Math.PI / 180));
                        Diagonal(cx + S - half, 0, slant, 0, bar, false, D, L);
                        H(bar, 0, cx, L, M);
                        H(bar, cx + S, W, M, L);
                        V(cx, bar, 1, D, L);
                        layer = 1;
                        V(cx, 0, bar, L, D);
                        break;
                    }
                    case "5":
                        H(0, 0, cx, L, L);
                        H(0, cx, W, M, M);
                        V(0, S, 0.256, D, D);
                        V(0, 0.256, 0.361, L, L);
                        H(0.567 - R, S, cx, M, D);
                        A(cx, 0.567, 270, 360, D, L);
                        V(W - S, 0.567, 1 - R, M, L);
                        A(cx, 1 - R, 0, 90, L, M);
                        A(cx, 1 - R, 90, 180, L, M);
                        break;
                    case "6":
                        A(cx, R, 180, 270, M, L);
                        A(cx, R, 270, 360, M, L);
                        V(0, R, 1 - R, L, M);
                        layer = 1;
                        A(cx, 1 - R, 180, 270, M, L);
                        A(cx, 1 - R, 270, 360, M, L);
                        A(cx, 1 - R, 0, 90, L, D);
                        A(cx, 1 - R, 90, 180, L, D);
                        break;
                    case "7": {
                        const slant = 19;
                        const half = S / (2 * Math.cos(slant * Math.PI / 180));
                        const middle = (S + 1) / 2;
                        H(0, 0, cx, L, M);
                        H(0, cx, W, M, L);
                        Diagonal(W - half, S, slant, S, middle, false, D, L);
                        Diagonal(W - half, S, slant, middle, 1, false, L, M);
                        break;
                    }
                    case "8":
                        A(cx, R, 180, 270, M, L);
                        A(cx, R, 270, 360, L, D);
                        A(cx, R, 0, 90, D, L);
                        A(cx, R, 90, 180, L, M);
                        layer = 1;
                        A(cx, 1 - R, 180, 270, L, M);
                        A(cx, 1 - R, 270, 360, M, L);
                        A(cx, 1 - R, 0, 90, L, D);
                        A(cx, 1 - R, 90, 180, D, L);
                        break;
                    case "9":
                        V(W - S, R, 1 - R, M, L);
                        A(cx, 1 - R, 0, 90, M, L);
                        A(cx, 1 - R, 90, 180, M, L);
                        layer = 1;
                        A(cx, R, 0, 90, M, L);
                        A(cx, R, 90, 180, M, L);
                        A(cx, R, 180, 270, L, D);
                        A(cx, R, 270, 360, L, D);
                        break;
                    }
                };

                let x = 0;
                for (let i = 0; i < shown.length; ++i) {
                    const digit = shown.charAt(i);
                    const width = widthOf(digit);
                    if (clock.large) {
                        ox = ((i % 2) * (W + columnGap) + (W - width) / 2) * g;
                        oy = Math.floor(i / 2) * (1 + rowGap) * g;
                    } else {
                        ox = x * g;
                        oy = 0;
                        x += width + letterGap;
                    }
                    draw(digit);
                }
                return out;
            }

            Shape {
                anchors.fill: parent
                layer.enabled: true
                layer.samples: 8
                layer.smooth: true

                ShapePath {
                    fillColor: metro.colours[0]
                    strokeColor: "transparent"
                    strokeWidth: -1
                    fillRule: ShapePath.WindingFill
                    PathSvg { path: metro.paths[0][0] }
                }
                ShapePath {
                    fillColor: metro.colours[1]
                    strokeColor: "transparent"
                    strokeWidth: -1
                    fillRule: ShapePath.WindingFill
                    PathSvg { path: metro.paths[0][1] }
                }
                ShapePath {
                    fillColor: metro.colours[2]
                    strokeColor: "transparent"
                    strokeWidth: -1
                    fillRule: ShapePath.WindingFill
                    PathSvg { path: metro.paths[0][2] }
                }
                ShapePath {
                    fillColor: metro.colours[0]
                    strokeColor: "transparent"
                    strokeWidth: -1
                    fillRule: ShapePath.WindingFill
                    PathSvg { path: metro.paths[1][0] }
                }
                ShapePath {
                    fillColor: metro.colours[1]
                    strokeColor: "transparent"
                    strokeWidth: -1
                    fillRule: ShapePath.WindingFill
                    PathSvg { path: metro.paths[1][1] }
                }
                ShapePath {
                    fillColor: metro.colours[2]
                    strokeColor: "transparent"
                    strokeWidth: -1
                    fillRule: ShapePath.WindingFill
                    PathSvg { path: metro.paths[1][2] }
                }
            }
        }
    }
}
