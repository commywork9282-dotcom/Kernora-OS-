/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

.pragma library

const checkLength = [7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28];
const blockCount = [1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6, 6, 6, 6, 7, 8];
const levelBits = 1;

const exps = [];
const logs = [];
for (let i = 0, value = 1; i < 255; ++i) {
    exps[i] = value;
    logs[value] = i;
    value <<= 1;
    if (value > 255) {
        value ^= 0x11d;
    }
}

function multiply(a, b) {
    return a === 0 || b === 0 ? 0 : exps[(logs[a] + logs[b]) % 255];
}

function divisor(degree) {
    const result = new Array(degree).fill(0);
    result[degree - 1] = 1;
    for (let i = 0; i < degree; ++i) {
        for (let j = 0; j < degree; ++j) {
            result[j] = multiply(result[j], exps[i]);
            if (j + 1 < degree) {
                result[j] ^= result[j + 1];
            }
        }
    }
    return result;
}

function remainder(data, by) {
    const result = new Array(by.length).fill(0);
    for (const value of data) {
        const factor = value ^ result.shift();
        result.push(0);
        for (let i = 0; i < by.length; ++i) {
            result[i] ^= multiply(by[i], factor);
        }
    }
    return result;
}

function rawModules(version) {
    let total = (16 * version + 128) * version + 64;
    if (version >= 2) {
        const marks = Math.floor(version / 7) + 2;
        total -= (25 * marks - 10) * marks - 55;
        if (version >= 7) {
            total -= 36;
        }
    }
    return total;
}

function dataLength(version) {
    return Math.floor(rawModules(version) / 8) - checkLength[version - 1] * blockCount[version - 1];
}

function utf8(text) {
    const bytes = [];
    for (const letter of unescape(encodeURIComponent(text))) {
        bytes.push(letter.charCodeAt(0));
    }
    return bytes;
}

function put(bits, value, length) {
    for (let i = length - 1; i >= 0; --i) {
        bits.push((value >>> i) & 1);
    }
}

function codewords(text) {
    const bytes = utf8(text);
    const wide = bytes.some(value => value > 127);
    for (let version = 1; version <= checkLength.length; ++version) {
        const bits = [];
        if (wide) {
            put(bits, 7, 4);
            put(bits, 26, 8);
        }
        put(bits, 4, 4);
        put(bits, bytes.length, version < 10 ? 8 : 16);
        const room = dataLength(version) * 8;
        if (bits.length + bytes.length * 8 > room) {
            continue;
        }
        bytes.forEach(value => put(bits, value, 8));
        put(bits, 0, Math.min(4, room - bits.length));
        put(bits, 0, (8 - bits.length % 8) % 8);
        for (let pad = 0xec; bits.length < room; pad ^= 0xec ^ 0x11) {
            put(bits, pad, 8);
        }
        const data = [];
        for (let i = 0; i < bits.length; i += 8) {
            data.push(parseInt(bits.slice(i, i + 8).join(""), 2));
        }
        return { version: version, data: data };
    }
    return null;
}

function interleaved(version, data) {
    const blocks = blockCount[version - 1];
    const check = checkLength[version - 1];
    const total = Math.floor(rawModules(version) / 8);
    const shortBlocks = blocks - total % blocks;
    const shortLength = Math.floor(total / blocks) - check;
    const by = divisor(check);
    const parts = [];
    for (let i = 0, at = 0; i < blocks; ++i) {
        const length = shortLength + (i < shortBlocks ? 0 : 1);
        const chunk = data.slice(at, at + length);
        at += length;
        parts.push({ data: chunk, check: remainder(chunk, by) });
    }
    const result = [];
    for (let i = 0; i <= shortLength; ++i) {
        parts.forEach(part => {
            if (i < part.data.length) {
                result.push(part.data[i]);
            }
        });
    }
    for (let i = 0; i < check; ++i) {
        parts.forEach(part => result.push(part.check[i]));
    }
    return result;
}

function alignment(version, size) {
    if (version === 1) {
        return [];
    }
    const count = Math.floor(version / 7) + 2;
    const step = Math.ceil((version * 4 + 4) / (count * 2 - 2)) * 2;
    const result = [6];
    for (let at = size - 7; result.length < count; at -= step) {
        result.splice(1, 0, at);
    }
    return result;
}

function masked(mask, x, y) {
    switch (mask) {
    case 0: return (x + y) % 2 === 0;
    case 1: return y % 2 === 0;
    case 2: return x % 3 === 0;
    case 3: return (x + y) % 3 === 0;
    case 4: return (Math.floor(x / 3) + Math.floor(y / 2)) % 2 === 0;
    case 5: return x * y % 2 + x * y % 3 === 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 === 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 === 0;
    }
}

function penalty(cells, size) {
    let result = 0;
    let dark = 0;
    const lines = [];
    for (let i = 0; i < size; ++i) {
        lines.push(cells[i].join(""));
        lines.push(cells.map(row => row[i]).join(""));
        dark += cells[i].reduce((sum, value) => sum + value, 0);
    }
    for (const line of lines) {
        for (const run of line.match(/0+|1+/g)) {
            if (run.length >= 5) {
                result += run.length - 2;
            }
        }
        const framed = "0000" + line + "0000";
        for (let at = framed.indexOf("1011101"); at >= 0; at = framed.indexOf("1011101", at + 1)) {
            if (framed.slice(at - 4, at) === "0000") {
                result += 40;
            }
            if (framed.slice(at + 7, at + 11) === "0000") {
                result += 40;
            }
        }
    }
    for (let y = 0; y < size - 1; ++y) {
        for (let x = 0; x < size - 1; ++x) {
            const value = cells[y][x];
            if (value === cells[y][x + 1] && value === cells[y + 1][x] && value === cells[y + 1][x + 1]) {
                result += 3;
            }
        }
    }
    return result + Math.max(0, Math.ceil(Math.abs(dark * 20 - size * size * 10) / (size * size)) - 1) * 10;
}

function encode(text) {
    const packed = codewords(text);
    if (packed === null) {
        return { size: 0, cells: [] };
    }
    const version = packed.version;
    const size = version * 4 + 17;
    const cells = Array.from({ length: size }, () => new Array(size).fill(0));
    const fixed = Array.from({ length: size }, () => new Array(size).fill(false));

    function set(x, y, value) {
        cells[y][x] = value ? 1 : 0;
        fixed[y][x] = true;
    }

    function drawFormat(mask) {
        const data = levelBits << 3 | mask;
        let rest = data;
        for (let i = 0; i < 10; ++i) {
            rest = rest << 1 ^ (rest >>> 9) * 0x537;
        }
        const bits = (data << 10 | rest) ^ 0x5412;
        const bit = i => (bits >>> i & 1) === 1;
        for (let i = 0; i <= 5; ++i) {
            set(8, i, bit(i));
        }
        set(8, 7, bit(6));
        set(8, 8, bit(7));
        set(7, 8, bit(8));
        for (let i = 9; i < 15; ++i) {
            set(14 - i, 8, bit(i));
        }
        for (let i = 0; i < 8; ++i) {
            set(size - 1 - i, 8, bit(i));
        }
        for (let i = 8; i < 15; ++i) {
            set(8, size - 15 + i, bit(i));
        }
        set(8, size - 8, true);
    }

    for (let i = 0; i < size; ++i) {
        set(6, i, i % 2 === 0);
        set(i, 6, i % 2 === 0);
    }
    for (const [cx, cy] of [[3, 3], [size - 4, 3], [3, size - 4]]) {
        for (let dy = -4; dy <= 4; ++dy) {
            for (let dx = -4; dx <= 4; ++dx) {
                const x = cx + dx, y = cy + dy;
                if (x >= 0 && x < size && y >= 0 && y < size) {
                    const far = Math.max(Math.abs(dx), Math.abs(dy));
                    set(x, y, far !== 2 && far !== 4);
                }
            }
        }
    }
    const marks = alignment(version, size);
    for (let i = 0; i < marks.length; ++i) {
        for (let j = 0; j < marks.length; ++j) {
            if ((i === 0 && j === 0) || (i === 0 && j === marks.length - 1) || (i === marks.length - 1 && j === 0)) {
                continue;
            }
            for (let dy = -2; dy <= 2; ++dy) {
                for (let dx = -2; dx <= 2; ++dx) {
                    set(marks[i] + dx, marks[j] + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1);
                }
            }
        }
    }
    drawFormat(0);
    if (version >= 7) {
        let rest = version;
        for (let i = 0; i < 12; ++i) {
            rest = rest << 1 ^ (rest >>> 11) * 0x1f25;
        }
        const bits = version << 12 | rest;
        for (let i = 0; i < 18; ++i) {
            const value = (bits >>> i & 1) === 1;
            const a = size - 11 + i % 3, b = Math.floor(i / 3);
            set(a, b, value);
            set(b, a, value);
        }
    }

    const stream = interleaved(version, packed.data);
    let at = 0;
    for (let right = size - 1; right >= 1; right -= 2) {
        if (right === 6) {
            right = 5;
        }
        for (let vertical = 0; vertical < size; ++vertical) {
            for (let j = 0; j < 2; ++j) {
                const x = right - j;
                const y = (right + 1 & 2) === 0 ? size - 1 - vertical : vertical;
                if (!fixed[y][x] && at < stream.length * 8) {
                    cells[y][x] = stream[at >>> 3] >>> 7 - (at & 7) & 1;
                    ++at;
                }
            }
        }
    }

    function flip(mask) {
        for (let y = 0; y < size; ++y) {
            for (let x = 0; x < size; ++x) {
                if (!fixed[y][x] && masked(mask, x, y)) {
                    cells[y][x] ^= 1;
                }
            }
        }
    }

    let best = 0, least = Infinity;
    for (let mask = 0; mask < 8; ++mask) {
        flip(mask);
        drawFormat(mask);
        const score = penalty(cells, size);
        if (score < least) {
            least = score;
            best = mask;
        }
        flip(mask);
    }
    flip(best);
    drawFormat(best);
    return { size: size, cells: cells };
}
