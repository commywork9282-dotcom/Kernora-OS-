/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

.pragma library
.import "m3/materialshapes.js" as MaterialShapes

const settled = 3000;
const inset = 2 / 17;

const lobed = {
    six: { points: 6, outer: 26, inner: 20, tip: 0.5, dip: 0.35 },
    eight: { points: 8, outer: 25.5, inner: 19.5, tip: 0.5, dip: 0.5 },
    ten: { points: 10, outer: 24, inner: 21.5, tip: 0.4, dip: 0.5 }
};

function bezier(a, b, at) {
    const rest = 1 - at;
    return 3 * rest * rest * at * a + 3 * rest * at * at * b + at * at * at;
}

const easing = (function () {
    const table = [];
    for (let i = 0; i <= 256; ++i) {
        const x = i / 256;
        const second = x > 1 / 6;
        const fromX = second ? 1 / 6 : 0, spanX = second ? 5 / 6 : 1 / 6;
        const fromY = second ? 0.4 : 0, spanY = second ? 0.6 : 0.4;
        const c = second ? [0.208333, 0.82, 0.25, 1] : [0.05, 0, 0.133333, 0.06];
        const local = [(c[0] - fromX) / spanX, (c[1] - fromY) / spanY, (c[2] - fromX) / spanX, (c[3] - fromY) / spanY];
        let low = 0, high = 1;
        for (let step = 0; step < 24; ++step) {
            const middle = (low + high) / 2;
            if (bezier(local[0], local[2], middle) < (x - fromX) / spanX) {
                low = middle;
            } else {
                high = middle;
            }
        }
        table.push(fromY + spanY * bezier(local[1], local[3], low));
    }
    return table;
})();

function emphasized(at) {
    if (!(at > 0)) {
        return 0;
    }
    if (at >= 1) {
        return 1;
    }
    const place = at * 256;
    const index = Math.floor(place);
    return easing[index] + (easing[index + 1] - easing[index]) * (place - index);
}

function spring(time) {
    if (time >= 1500) {
        return 1;
    }
    const damping = 0.63;
    const natural = 2 * Math.PI / 960;
    const swing = natural * Math.sqrt(1 - damping * damping);
    return 1 - Math.exp(-damping * natural * time) * (Math.cos(swing * time) + damping * natural / swing * Math.sin(swing * time));
}

function zoom(time) {
    if (time < 300) {
        return 0;
    }
    return time >= 1000 ? 1 : (Math.cos((time / 1000 - 1) * Math.PI) + 1) / 2;
}

function sizeOf(motion, time) {
    if (time < 0) {
        return 0;
    }
    return motion === "spring" ? spring(time) : motion === "zoom" ? zoom(time) : emphasized(time / 1000);
}

function pick(list) {
    return list[Math.floor(Math.random() * list.length)];
}

function shuffled(list) {
    const rest = list.slice(), result = [];
    while (rest.length > 0) {
        result.push(rest.splice(Math.floor(Math.random() * rest.length), 1)[0]);
    }
    return result;
}

function centres() {
    return shuffled(["six", "eight", "ten"]);
}

function corners(name) {
    const shape = lobed[name];
    const points = [];
    for (let i = 0; i < shape.points * 2; ++i) {
        const angle = i * Math.PI / shape.points - Math.PI / 2;
        const radius = i % 2 ? shape.inner : shape.outer;
        points.push([radius * Math.cos(angle), radius * Math.sin(angle)]);
    }
    return points.map((point, i) => {
        const cut = i % 2 ? shape.dip : shape.tip;
        const before = points[(i + points.length - 1) % points.length];
        const after = points[(i + 1) % points.length];
        return {
            from: [point[0] + (before[0] - point[0]) * cut, point[1] + (before[1] - point[1]) * cut],
            over: point,
            to: [point[0] + (after[0] - point[0]) * cut, point[1] + (after[1] - point[1]) * cut]
        };
    });
}

function outline(name) {
    return corners(name).map((corner, i) => (i === 0 ? "M" : "L") + corner.from.join(",") + "Q" + corner.over.join(",") + "," + corner.to.join(",")).join("") + "Z";
}

const curves = {
    six: corners("six"),
    eight: corners("eight"),
    ten: corners("ten")
};

const clover = (function () {
    const steps = [];
    const marks = MaterialShapes.shapes.cookie4.path.match(/[MLCZ]|-?[\d.]+/g);
    const length = { M: 2, L: 2, C: 6, Z: 0 };
    let kind = "M";
    for (let i = 0; i < marks.length;) {
        if (length[marks[i]] !== undefined) {
            kind = marks[i++];
        }
        if (length[kind] === 0) {
            continue;
        }
        steps.push({ kind: kind, points: marks.slice(i, i + length[kind]).map(value => Number(value) / MaterialShapes.units - 0.5) });
        i += length[kind];
    }
    return steps;
})();

function build(matrix) {
    const size = matrix.size;
    const pieces = [];
    if (size === 0) {
        return pieces;
    }
    const taken = Array.from({ length: size }, () => new Array(size).fill(false));
    const half = size / 2;

    function dark(x, y) {
        return x < size && y < size && matrix.cells[y][x] === 1 && !taken[y][x];
    }

    function free(x, y, w, h) {
        for (let j = 0; j < h; ++j) {
            for (let i = 0; i < w; ++i) {
                if (!dark(x + i, y + j)) {
                    return false;
                }
            }
        }
        return true;
    }

    function far(x, y, w, h) {
        return Math.hypot(x + w / 2 - half, y + h / 2 - half) / (1.414 * half);
    }

    function tone(w, h) {
        if (h === 1 && Math.random() <= [0.2, 0.04, 0.01, 0][w - 1]) {
            return "tertiary";
        }
        return pick(["primary", "secondary"]);
    }

    function add(x, y, w, h, kind, motion, turn) {
        const single = w === 1 && h === 1;
        pieces.push({
            x: x, y: y, w: w, h: h, kind: kind, motion: motion, turn: turn || 0,
            tone: tone(w, h), alpha: 1,
            delay: far(x, y, w, h) * 1000 + (single ? 0 : Math.random() * 400)
        });
        for (let j = 0; j < h; ++j) {
            for (let i = 0; i < w; ++i) {
                taken[y + j][x + i] = true;
            }
        }
    }

    function bar(x, y, length) {
        if (length === 2 || (length === 3 && Math.random() < 0.5)) {
            add(x, y, length, 1, "pill", "spring");
        } else if (Math.random() > 0.5) {
            add(x, y, 1, 1, "cap", "zoom");
            add(x + 1, y, length - 1, 1, "cap", "spring", 2);
        } else {
            add(x, y, length - 1, 1, "cap", "spring");
            add(x + length - 1, y, 1, 1, "cap", "zoom", 2);
        }
    }

    for (const [left, top] of [[0, 0], [size - 7, 0], [0, size - 7]]) {
        for (let y = 0; y < 7; ++y) {
            for (let x = 0; x < 7; ++x) {
                if (matrix.cells[top + y][left + x] === 1) {
                    taken[top + y][left + x] = true;
                }
            }
        }
    }
    for (const side of [3, 2]) {
        for (let y = 0; y <= size - side; ++y) {
            for (let x = 0; x <= size - side; ++x) {
                if (free(x, y, side, side)) {
                    add(x, y, side, side, pick(["round", "clover", "six", "ten", "eight"]), "spring", Math.floor(Math.random() * 4));
                }
            }
        }
    }
    for (let y = 0; y < size; ++y) {
        for (let x = 0; x <= size - 4; ++x) {
            if (free(x, y, 4, 1)) {
                bar(x, y, 4);
            }
        }
    }
    for (const length of [3, 2]) {
        for (let y = 0; y < size; ++y) {
            for (let x = 0; x < size; ++x) {
                const across = free(x, y, length, 1), down = free(x, y, 1, length);
                if (across && (!down || Math.random() < 0.5)) {
                    bar(x, y, length);
                } else if (down) {
                    add(x, y, 1, length, "pill", "spring");
                }
            }
        }
    }
    const lights = [["primary", 0.15], ["ink", 0.1], ["tertiaryContainer", 0.3]];
    for (let y = 0; y < size; ++y) {
        for (let x = 0; x < size; ++x) {
            if (dark(x, y)) {
                add(x, y, 1, 1, pick(["round", "drop", "tile"]), "zoom");
            } else if (matrix.cells[y][x] === 0 && !(y < 7 && (x < 7 || x >= size - 7)) && !(y >= size - 7 && x < 7)) {
                const [light, alpha] = pick(lights);
                pieces.push({
                    x: x, y: y, w: 1, h: 1, kind: pick(["round", "drop", "tile"]), motion: "emphasized", turn: 0,
                    tone: light, alpha: alpha, delay: 83 + 1250 * far(x, y, 1, 1)
                });
            }
        }
    }
    return pieces;
}

function box(context, w, h, topLeft, topRight, bottomRight, bottomLeft) {
    const x = -w / 2 + inset, y = -h / 2 + inset, right = w / 2 - inset, bottom = h / 2 - inset;
    const pull = 0.5523;
    context.moveTo(x + topLeft, y);
    context.lineTo(right - topRight, y);
    context.bezierCurveTo(right - topRight * (1 - pull), y, right, y + topRight * (1 - pull), right, y + topRight);
    context.lineTo(right, bottom - bottomRight);
    context.bezierCurveTo(right, bottom - bottomRight * (1 - pull), right - bottomRight * (1 - pull), bottom, right - bottomRight, bottom);
    context.lineTo(x + bottomLeft, bottom);
    context.bezierCurveTo(x + bottomLeft * (1 - pull), bottom, x, bottom - bottomLeft * (1 - pull), x, bottom - bottomLeft);
    context.lineTo(x, y + topLeft);
    context.bezierCurveTo(x, y + topLeft * (1 - pull), x + topLeft * (1 - pull), y, x + topLeft, y);
    context.closePath();
}

function trace(context, piece) {
    const full = Math.min(piece.w, piece.h) / 2 - inset;
    switch (piece.kind) {
    case "round":
    case "pill":
        box(context, piece.w, piece.h, full, full, full, full);
        break;
    case "cap":
        box(context, piece.w, piece.h, full, 0, 0, full);
        break;
    case "drop":
        box(context, piece.w, piece.h, full, full, 0, full);
        break;
    case "tile":
        box(context, piece.w, piece.h, 3 / 17, 3 / 17, 3 / 17, 3 / 17);
        break;
    case "clover":
        for (const step of clover) {
            const p = step.points.map(value => value * 2 * full);
            if (step.kind === "M") {
                context.moveTo(p[0], p[1]);
            } else if (step.kind === "L") {
                context.lineTo(p[0], p[1]);
            } else if (step.kind === "C") {
                context.bezierCurveTo(p[0], p[1], p[2], p[3], p[4], p[5]);
            }
        }
        context.closePath();
        break;
    default: {
        const k = full / 23.5;
        curves[piece.kind].forEach((corner, i) => {
            if (i === 0) {
                context.moveTo(corner.from[0] * k, corner.from[1] * k);
            } else {
                context.lineTo(corner.from[0] * k, corner.from[1] * k);
            }
            context.quadraticCurveTo(corner.over[0] * k, corner.over[1] * k, corner.to[0] * k, corner.to[1] * k);
        });
        context.closePath();
    }
    }
}

function paint(context, pieces, module, tones, now) {
    for (const piece of pieces) {
        const size = sizeOf(piece.motion, now - piece.delay);
        if (size <= 0) {
            continue;
        }
        context.save();
        context.translate((piece.x + piece.w / 2) * module, (piece.y + piece.h / 2) * module);
        if (piece.turn !== 0) {
            context.rotate(piece.turn * Math.PI / 2);
        }
        context.scale(size * module, size * module);
        context.globalAlpha = piece.alpha;
        context.fillStyle = tones[piece.tone];
        context.beginPath();
        trace(context, piece);
        context.fill();
        context.restore();
    }
}

function dots(half, code) {
    const result = [];
    for (let tries = 0; tries < 6000 && result.length < 83; ++tries) {
        const x = (Math.random() * 2 - 1) * half, y = (Math.random() * 2 - 1) * half;
        const angle = Math.atan2(y, x);
        const edge = half * (0.885 + 0.313 * Math.pow(Math.sin(2 * angle), 2));
        if (Math.hypot(x, y) > edge - 6 || Math.max(Math.abs(x), Math.abs(y)) < code - 1) {
            continue;
        }
        if (result.some(other => Math.hypot(other.x - x, other.y - y) < 7)) {
            continue;
        }
        const [tone, alpha] = pick([["primary", 0.15], ["ink", 0.1], ["tertiaryContainer", 0.3]]);
        result.push({
            x: x, y: y, tone: tone, alpha: alpha, round: Math.random() < 0.5,
            reach: 0.8 + Math.random() * 1.7, sway: 0.3 + Math.random() * 0.9,
            phase: Math.random() * 2 * Math.PI, turn: Math.random() * 2 * Math.PI
        });
    }
    return result;
}
