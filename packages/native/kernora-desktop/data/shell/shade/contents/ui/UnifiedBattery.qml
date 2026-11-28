/*
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import "BatteryGlyphs.js" as Glyphs

Item {
    id: root

    property int level: 0
    property bool unknown: false
    property bool charging: false
    property bool powerSave: false
    property bool defend: false
    property bool showPercent: true
    property bool darkTheme: false
    property real iconScale: 1

    readonly property bool full: !unknown && level >= 100
    readonly property var attribution: unknown ? Glyphs.question
        : powerSave ? Glyphs.plus
        : defend ? Glyphs.defend
        : charging ? Glyphs.bolt
        : null
    readonly property string profile: attribution === Glyphs.bolt || attribution === Glyphs.defend ? "charging"
        : attribution === Glyphs.plus ? "powerSave"
        : !unknown && level <= Glyphs.criticalLevel ? "error"
        : "default"
    readonly property var glyphs: {
        if (!showPercent || unknown) {
            return [];
        }
        const text = String(Math.max(0, Math.min(100, level)));
        const list = [];
        for (let i = 0; i < text.length; ++i) {
            list.push(Glyphs.digits[text.charCodeAt(i) - 48]);
        }
        return list;
    }
    readonly property var colors: {
        const fills = { "charging": "#18cc47", "error": "#ff0e01", "powerSave": "#ffc917" };
        const plain = profile === "default";
        if (darkTheme) {
            return {
                attribution: "#ffffff",
                glyph: Qt.rgba(0, 0, 0, 0.75),
                fill: plain ? "#ffffff" : fills[profile],
                backgroundOnly: Qt.rgba(1, 1, 1, 0.45),
                backgroundWithGlyph: Qt.rgba(1, 1, 1, 0.55)
            };
        }
        return {
            attribution: "#000000",
            glyph: plain ? Qt.rgba(1, 1, 1, 0.9) : Qt.rgba(0, 0, 0, 0.75),
            fill: plain ? "#000000" : fills[profile],
            backgroundOnly: Qt.rgba(0, 0, 0, 0.2),
            backgroundWithGlyph: plain ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(0, 0, 0, 0.2)
        };
    }
    readonly property color frameColor: full ? colors.fill : glyphs.length > 0 ? colors.backgroundWithGlyph : colors.backgroundOnly

    readonly property int bodyWidth: Math.round(Glyphs.body.width * iconScale)
    readonly property int bodyHeight: Math.round(Glyphs.body.height * iconScale)
    readonly property int capWidth: Math.round(Glyphs.cap.width * iconScale)
    readonly property int capHeight: Math.round(Glyphs.cap.height * iconScale)
    readonly property int attributionWidth: attribution ? Math.round(attribution.width * iconScale) : 0
    readonly property int attributionHeight: attribution ? Math.round(attribution.height * iconScale) : 0

    implicitWidth: bodyWidth + (attribution ? Math.round(attributionWidth * 0.8) : capWidth + Math.round(iconScale))
    implicitHeight: bodyHeight

    onColorsChanged: canvas.requestPaint()
    onGlyphsChanged: canvas.requestPaint()
    onAttributionChanged: canvas.requestPaint()
    onLevelChanged: canvas.requestPaint()
    onFullChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        width: root.implicitWidth
        height: root.implicitHeight
        anchors.verticalCenter: parent.verticalCenter
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const colors = root.colors;
            const body = Glyphs.body;

            const s = Math.min(root.bodyWidth / body.width, root.bodyHeight / body.height);
            ctx.save();
            ctx.scale(s, s);
            ctx.fillStyle = root.frameColor;
            ctx.beginPath();
            ctx.roundedRect(0, 0, body.width, body.height, body.radius, body.radius);
            ctx.fill();
            if (!root.full && !root.unknown && root.level > 0) {
                ctx.save();
                ctx.beginPath();
                ctx.rect(0, 0, Math.ceil(root.level / 100 * body.width), body.height);
                ctx.clip();
                ctx.fillStyle = colors.fill;
                ctx.beginPath();
                ctx.roundedRect(0, 0, body.width, body.height, body.radius, body.radius);
                ctx.fill();
                ctx.restore();
            }
            const glyphs = root.glyphs;
            let total = 0;
            for (let i = 0; i < glyphs.length; ++i) {
                total += glyphs[i].width + (i > 0 ? Glyphs.glyphPadding : 0);
            }
            let offset = (body.width - total) / 2;
            ctx.fillStyle = colors.glyph;
            for (let i = 0; i < glyphs.length; ++i) {
                ctx.save();
                ctx.translate(offset, (body.height - glyphs[i].height) / 2);
                ctx.path = glyphs[i].path;
                ctx.fill();
                ctx.restore();
                offset += glyphs[i].width + Glyphs.glyphPadding;
            }
            ctx.restore();

            const attr = root.attribution;
            if (attr) {
                const a = Math.min(root.attributionWidth / attr.width, root.attributionHeight / attr.height);
                ctx.save();
                ctx.translate(Math.round(root.bodyWidth - 0.2 * root.attributionWidth),
                              Math.round((root.bodyHeight - root.attributionHeight) / 2));
                ctx.scale(a, a);
                ctx.globalCompositeOperation = "destination-out";
                ctx.strokeStyle = "#000000";
                ctx.lineWidth = 2;
                ctx.miterLimit = 4;
                ctx.path = attr.path;
                ctx.stroke();
                ctx.globalCompositeOperation = "source-over";
                ctx.fillStyle = colors.attribution;
                ctx.path = attr.path;
                ctx.fill();
                ctx.restore();
            } else {
                const cap = Glyphs.cap;
                const c = Math.min(root.capWidth / cap.width, root.capHeight / cap.height);
                ctx.save();
                ctx.translate(root.bodyWidth + Math.round(root.iconScale), Math.round((root.bodyHeight - root.capHeight) / 2));
                ctx.scale(c, c);
                ctx.fillStyle = root.frameColor;
                ctx.path = cap.path;
                ctx.fill();
                ctx.restore();
            }
        }
    }
}
