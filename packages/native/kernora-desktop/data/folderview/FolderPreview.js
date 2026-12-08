/*
    SPDX-FileCopyrightText: 2017-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

.pragma library

function cornerRatio(shape) {
    switch (String(shape)) {
    case "square":
    case "four_sided_cookie":
        return 1 / 3;
    case "arch":
        return 1 / 4;
    default:
        return 1;
    }
}

function radius(shape, side) {
    return cornerRatio(shape) * side / 2;
}

function backgroundSide(iconSide) {
    return Math.round(0.92 * iconSide);
}

function scaleFor(count) {
    return count <= 3 ? 0.51 : 0.44;
}

function position(index, count, side) {
    const n = Math.max(count, 2);
    let i = index;
    if (n === 4 && i === 3) {
        i = 2;
    } else if (n === 4 && i === 2) {
        i = 3;
    }
    const dilation = n === 3 ? 0.15 : n === 4 ? 0.12 : 0;
    const r = 1.2 * side / 2 * (1 + dilation);
    const shift = n === 3 ? Math.PI / 2 : n === 4 ? Math.PI / 4 : 0;
    const theta = Math.PI - shift - i * (2 * Math.PI / n);
    const size = scaleFor(n) * side;
    return {
        x: side / 2 + r * Math.cos(theta) / 2 - size / 2,
        y: side / 2 - r * Math.sin(theta) / 2 - size / 2,
        size: size
    };
}

function preview(index, count, side) {
    const shown = Math.min(count, 4);
    if (index >= 4) {
        const size = scaleFor(shown) * side;
        return { x: side / 2 - size / 2, y: side / 2 - size / 2, size: size };
    }
    return position(index, shown, side);
}

function spring(index, count, columns, side) {
    if (count <= 4) {
        return position(index, count, side);
    }
    const first = position(0, 4, side);
    const last = position(3, 4, side);
    const col = index % columns;
    const row = Math.floor(index / columns);
    return {
        x: first.x + col * (last.x - first.x),
        y: first.y + row * (last.y - first.y),
        size: scaleFor(count) * side
    };
}

function previewColor(m) {
    if (m.dark) {
        return m.surfaceContainer;
    }
    return Qt.tint(m.secondaryContainer, Qt.rgba(m.secondary.r, m.secondary.g, m.secondary.b, 0.2));
}
