/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick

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

            readonly property var axes: MClockStyle.presets[Math.max(0, Math.min(MClockStyle.presets.length - 1, clock.preset))]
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
                font.variableAxes: { "wght": flex.axes.weight, "wdth": flex.axes.width, "ROND": clock.round ? 100 : 0, "slnt": 0, "opsz": 144 }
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
            readonly property real stepX: digitWidth * 0.8
            readonly property real stepY: tight.height * 0.84

            implicitWidth: digitWidth + stepX
            implicitHeight: tight.height + stepY

            Text {
                id: probe
                visible: false
                text: "0"
                font.family: M3.typeface
                font.pixelSize: Math.max(1, Math.round(overlap.size))
                font.variableAxes: { "wght": 1000, "wdth": 112, "ROND": 0, "opsz": 144 }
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

            Repeater {
                model: 4

                delegate: Text {
                    required property int index
                    readonly property int column: index % 2
                    readonly property int row: Math.floor(index / 2)
                    readonly property bool front: index === 0 || index === 3

                    z: front ? 1 : 0
                    x: column * overlap.stepX + (overlap.digitWidth - implicitWidth) / 2
                    y: row * overlap.stepY - baselineOffset - overlap.tight.y
                    text: clock.digits.charAt(index)
                    color: clock.tint(front ? clock.tones.front : clock.tones.back)
                    font: probe.font
                    renderType: Text.QtRendering
                }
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
            readonly property real target: clock.kind === "calligraphy" ? 0.98 : clock.kind === "growth" ? 0.9 : 1.02
            readonly property real squeeze: clock.kind === "calligraphy" ? 0.7 : clock.kind === "growth" ? 0.8 : 1
            readonly property real thicken: clock.kind === "handwritten" ? Math.max(1, clock.fontSize * 0.012) : 0
            readonly property real gap: clock.kind === "calligraphy" ? -0.08 : clock.kind === "handwritten" ? -0.04 : 0.03
            readonly property real ratio: Math.max(0.05, base.tightBoundingRect.height / 100)
            readonly property real size: (clock.large ? clock.fontSize * target : clock.fontSize * 0.62) / ratio
            readonly property rect tight: measure.tightBoundingRect
            readonly property real rowWidth: Math.max(top.implicitWidth, bottom.implicitWidth) * squeeze

            implicitWidth: clock.large ? rowWidth : single.implicitWidth * squeeze
            implicitHeight: clock.large ? tight.height * (2 + gap) : tight.height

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
            readonly property real stepX: digitWidth * 0.8
            readonly property real stepY: tight.height * 0.8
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
                            color: clock.mono ? "transparent" : clock.tones.outlines[bubble.index]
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

            readonly property real size: clock.fontSize * 2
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
                font.pixelSize: Math.max(1, Math.round(dial.size * 0.34))
                font.variableAxes: { "wght": 750, "wdth": 100, "ROND": 0, "opsz": 144 }
            }
            Measure {
                id: measure
                font: probe.font
            }

            Repeater {
                model: [
                    { text: "12", x: 0.5, y: 0.2 },
                    { text: "3", x: 0.82, y: 0.52 },
                    { text: "6", x: 0.5, y: 0.82 },
                    { text: "9", x: 0.18, y: 0.48 }
                ]

                delegate: Text {
                    required property var modelData

                    x: modelData.x * dial.size - implicitWidth / 2
                    y: modelData.y * dial.size - baselineOffset - measure.tightBoundingRect.y - measure.tightBoundingRect.height / 2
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
                width: dial.size * 0.075
                length: dial.size * 0.27
                angle: dial.hoursNow * 30
                color: clock.tint(clock.tones.hand)
            }
            Hand {
                width: Math.max(1.5, dial.size * 0.014)
                length: dial.size * 0.44
                angle: dial.minutesNow * 6
                color: clock.tint(clock.tones.needle)
            }
            Hand {
                visible: !clock.mono
                width: Math.max(1, dial.size * 0.006)
                length: dial.size * 0.46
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
                y: time.height + board.dateSize * 0.35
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
                y: board.height * 0.42 - height / 2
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

        Canvas {
            id: metro

            readonly property real unit: clock.large ? clock.fontSize / 8.6 : clock.fontSize / 11
            readonly property real glyphWidth: 4.6
            readonly property real glyphHeight: 8
            readonly property real space: 0.9
            readonly property var lanes: clock.tones.lanes
            readonly property string shown: clock.digits

            implicitWidth: clock.large ? (glyphWidth * 2 + space) * unit : (glyphWidth * 4 + space * 4.5) * unit
            implicitHeight: clock.large ? (glyphHeight * 2 + space) * unit : glyphHeight * unit

            onShownChanged: requestPaint()
            onLanesChanged: requestPaint()
            onUnitChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()

            Connections {
                target: clock
                function onMonoChanged(): void {
                    metro.requestPaint();
                }
                function onColourChanged(): void {
                    metro.requestPaint();
                }
            }

            function glyph(digit: string): var {
                const L = (x1, y1, x2, y2) => ({ line: true, x1: x1, y1: y1, x2: x2, y2: y2 });
                const A = (cx, cy, r, start, sweep) => ({ line: false, cx: cx, cy: cy, r: r, start: start, sweep: sweep });
                switch (digit) {
                case "0":
                    return [[L(0.5, 2.3, 0.5, 5.7), A(2.3, 5.7, 1.8, 180, -180), L(4.1, 5.7, 4.1, 2.3), A(2.3, 2.3, 1.8, 0, -180)]];
                case "1":
                    return [[L(1.2, 1.8, 2.9, 0.5), L(2.9, 0.5, 2.9, 7.5)]];
                case "2":
                    return [[A(2.3, 2.3, 1.8, 180, 225), L(3.57, 3.57, 0.5, 7.5), L(0.5, 7.5, 4.1, 7.5)]];
                case "3":
                    return [[A(2.3, 2.25, 1.75, 200, 250), A(2.3, 5.75, 1.75, 270, 250)]];
                case "4":
                    return [[L(3.4, 7.5, 3.4, 0.5), L(3.4, 0.5, 0.5, 5.4), L(0.5, 5.4, 4.1, 5.4)]];
                case "5":
                    return [[L(4.1, 0.5, 0.5, 0.5), L(0.5, 0.5, 0.5, 3.85), L(0.5, 3.85, 2.3, 3.85), A(2.3, 5.67, 1.82, 270, 210)]];
                case "6":
                    return [[A(2.3, 2.3, 1.8, 315, -135), L(0.5, 2.3, 0.5, 5.7), A(2.3, 5.7, 1.8, 180, -360)]];
                case "7":
                    return [[L(0.5, 0.5, 4.1, 0.5), L(4.1, 0.5, 1.6, 7.5)]];
                case "8":
                    return [[A(2.3, 2.25, 1.75, 90, 360)], [A(2.3, 5.75, 1.75, 270, 360)]];
                case "9":
                    return [[A(2.3, 2.3, 1.8, 0, 360), L(4.1, 2.3, 4.1, 5.7), A(2.3, 5.7, 1.8, 0, 135)]];
                }
                return [];
            }

            function strokeSegment(ctx: var, segment: var, offset: real, ox: real, oy: real): void {
                const u = unit;
                ctx.beginPath();
                if (segment.line) {
                    const dx = segment.x2 - segment.x1;
                    const dy = segment.y2 - segment.y1;
                    const length = Math.max(0.0001, Math.sqrt(dx * dx + dy * dy));
                    const nx = dy / length * offset;
                    const ny = -dx / length * offset;
                    ctx.moveTo(ox + (segment.x1 + nx) * u, oy + (segment.y1 + ny) * u);
                    ctx.lineTo(ox + (segment.x2 + nx) * u, oy + (segment.y2 + ny) * u);
                } else {
                    const r = segment.r + offset * (segment.sweep > 0 ? 1 : -1);
                    const a0 = segment.start * Math.PI / 180;
                    const a1 = (segment.start + segment.sweep) * Math.PI / 180;
                    ctx.arc(ox + segment.cx * u, oy + segment.cy * u, r * u, a0, a1, segment.sweep < 0);
                }
                ctx.stroke();
            }

            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                ctx.lineCap = "butt";
                ctx.lineWidth = unit * 0.5;
                const text = shown;
                const colours = lanes.map(c => clock.tint(c));
                for (let i = 0; i < text.length; ++i) {
                    let ox = 0;
                    let oy = 0;
                    if (clock.large) {
                        ox = (i % 2) * (glyphWidth + space) * unit;
                        oy = Math.floor(i / 2) * (glyphHeight + space) * unit;
                    } else {
                        ox = (i * (glyphWidth + space) + (i >= 2 ? space * 1.5 : 0)) * unit;
                    }
                    let counter = 0;
                    for (const stroke of glyph(text.charAt(i))) {
                        for (const segment of stroke) {
                            ctx.strokeStyle = colours[counter % 3];
                            strokeSegment(ctx, segment, 0.25, ox, oy);
                            ctx.strokeStyle = colours[(counter + 1) % 3];
                            strokeSegment(ctx, segment, -0.25, ox, oy);
                            counter += 1;
                        }
                    }
                }
            }
        }
    }
}
