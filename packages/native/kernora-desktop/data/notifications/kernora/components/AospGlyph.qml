/*
    SPDX-FileCopyrightText: 2024-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kernora.m3

Canvas {
    id: glyph

    property string path: ""
    property real viewport: 960
    property color color: M3.surfaceContent
    property real size: 24

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    onPaint: {
        const ctx = getContext("2d");
        ctx.reset();
        if (glyph.path === "") {
            return;
        }
        ctx.save();
        ctx.scale(width / glyph.viewport, height / glyph.viewport);
        ctx.fillStyle = glyph.color;
        ctx.path = glyph.path;
        ctx.fill();
        ctx.restore();
    }

    onColorChanged: requestPaint()
    onPathChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
}
