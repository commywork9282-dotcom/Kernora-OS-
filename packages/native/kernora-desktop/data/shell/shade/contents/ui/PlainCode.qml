/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

Canvas {
    id: code

    property var matrix: ({ size: 0, cells: [] })

    onMatrixChanged: requestPaint()
    onPaint: {
        const context = getContext("2d");
        context.reset();
        context.fillStyle = "#ffffff";
        context.fillRect(0, 0, width, height);
        const step = Math.floor(width / (matrix.size + 8));
        const edge = Math.round((width - step * matrix.size) / 2);
        context.fillStyle = "#000000";
        for (let y = 0; y < matrix.size; ++y) {
            for (let x = 0; x < matrix.size; ++x) {
                if (matrix.cells[y][x]) {
                    context.fillRect(edge + x * step, edge + y * step, step, step);
                }
            }
        }
    }
}
