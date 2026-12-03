# SPDX-FileCopyrightText: 2021-2025 Google LLC
# SPDX-FileCopyrightText: 2025 The Android Open Source Project
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: Apache-2.0
from __future__ import annotations

import math
from functools import lru_cache

STYLES = ("spritz", "tonal-spot", "vibrant", "expressive")
DEFAULT_STYLE = "tonal-spot"
NEUTRAL, TONAL_SPOT, VIBRANT, EXPRESSIVE, MONOCHROME = "spritz", "tonal-spot", "vibrant", "expressive", "monochrome"
GOOGLE_BLUE = (0x1B, 0x6E, 0xF3)

_SRGB_TO_XYZ = (
    (0.41233895, 0.35762064, 0.18051042),
    (0.2126, 0.7152, 0.0722),
    (0.01932141, 0.11916382, 0.95034478),
)
_WHITE_POINT_D65 = (95.047, 100.0, 108.883)
_SCALED_DISCOUNT_FROM_LINRGB = (
    (0.001200833568784504, 0.002389694492170889, 0.0002795742885861124),
    (0.0005891086651375999, 0.0029785502573438758, 0.0003270666104008398),
    (0.00010146692491640572, 0.0005364214359186694, 0.0032979401770712076),
)
_LINRGB_FROM_SCALED_DISCOUNT = (
    (1373.2198709594231, -1100.4251190754821, -7.278681089101213),
    (-271.815969077903, 559.6580465940733, -32.46047482791194),
    (1.9622899599665666, -57.173814538844006, 308.7233197812385),
)
_Y_FROM_LINRGB = (0.2126, 0.7152, 0.0722)


def _round(value: float) -> int:
    return math.floor(value + 0.5)


def _signum(value: float) -> int:
    return -1 if value < 0 else 0 if value == 0 else 1


def _clamp(low: float, high: float, value: float) -> float:
    if value < low:
        return low
    if value > high:
        return high
    return value


def _sanitize_degrees(degrees: float) -> float:
    degrees = math.fmod(degrees, 360.0)
    return degrees + 360.0 if degrees < 0 else degrees


def _lerp(start: float, stop: float, amount: float) -> float:
    return (1.0 - amount) * start + amount * stop


def _matrix_multiply(row, matrix) -> tuple[float, float, float]:
    return tuple(row[0] * m[0] + row[1] * m[1] + row[2] * m[2] for m in matrix)


def _lab_f(t: float) -> float:
    if t > 216.0 / 24389.0:
        return math.pow(t, 1.0 / 3.0)
    return (24389.0 / 27.0 * t + 16) / 116


def _lab_invf(ft: float) -> float:
    ft3 = ft * ft * ft
    if ft3 > 216.0 / 24389.0:
        return ft3
    return (116 * ft - 16) / (24389.0 / 27.0)


def y_from_lstar(lstar: float) -> float:
    return 100.0 * _lab_invf((lstar + 16.0) / 116.0)


def lstar_from_y(y: float) -> float:
    return _lab_f(y / 100.0) * 116.0 - 16.0


def _linearized(component: float) -> float:
    normalized = component / 255.0
    if normalized <= 0.040449936:
        return normalized / 12.92 * 100.0
    return math.pow((normalized + 0.055) / 1.055, 2.4) * 100.0


def _true_delinearized(component: float) -> float:
    normalized = component / 100.0
    if normalized <= 0.0031308:
        delinearized = normalized * 12.92
    else:
        delinearized = 1.055 * math.pow(normalized, 1.0 / 2.4) - 0.055
    return delinearized * 255.0


def _delinearized(component: float) -> int:
    return int(_clamp(0, 255, _round(_true_delinearized(component))))


def _rgb_from_linrgb(linrgb) -> tuple[int, int, int]:
    return (_delinearized(linrgb[0]), _delinearized(linrgb[1]), _delinearized(linrgb[2]))


def _rgb_from_lstar(lstar: float) -> tuple[int, int, int]:
    component = _delinearized(y_from_lstar(lstar))
    return (component, component, component)


class _ViewingConditions:

    def __init__(self) -> None:
        white = _WHITE_POINT_D65
        adapting = (200.0 / math.pi) * y_from_lstar(50.0) / 100.0
        r_w = white[0] * 0.401288 + white[1] * 0.650173 + white[2] * -0.051461
        g_w = white[0] * -0.250268 + white[1] * 1.204414 + white[2] * 0.045854
        b_w = white[0] * -0.002079 + white[1] * 0.048952 + white[2] * 0.953127
        f = 0.8 + 2.0 / 10.0
        self.c = _lerp(0.59, 0.69, (f - 0.9) * 10.0) if f >= 0.9 else _lerp(0.525, 0.59, (f - 0.8) * 10.0)
        d = f * (1.0 - (1.0 / 3.6) * math.exp((-adapting - 42.0) / 92.0))
        d = 1.0 if d > 1.0 else 0.0 if d < 0.0 else d
        self.nc = f
        self.rgb_d = (d * (100.0 / r_w) + 1.0 - d, d * (100.0 / g_w) + 1.0 - d, d * (100.0 / b_w) + 1.0 - d)
        k = 1.0 / (5.0 * adapting + 1.0)
        k4 = k * k * k * k
        k4f = 1.0 - k4
        self.fl = k4 * adapting + 0.1 * k4f * k4f * math.cbrt(5.0 * adapting)
        self.n = y_from_lstar(50.0) / white[1]
        self.z = 1.48 + math.sqrt(self.n)
        self.nbb = 0.725 / math.pow(self.n, 0.2)
        self.ncb = self.nbb
        factors = [math.pow(self.fl * self.rgb_d[i] * w / 100.0, 0.42) for i, w in enumerate((r_w, g_w, b_w))]
        rgb_a = [400.0 * x / (x + 27.13) for x in factors]
        self.aw = (2.0 * rgb_a[0] + rgb_a[1] + 0.05 * rgb_a[2]) * self.nbb
        self.fl_root = math.pow(self.fl, 0.25)


_VC = _ViewingConditions()


@lru_cache(maxsize=None)
def _cam(rgb: tuple[int, int, int]) -> tuple[float, float, float]:
    red, green, blue = (_linearized(c) for c in rgb)
    x = 0.41233895 * red + 0.35762064 * green + 0.18051042 * blue
    y = 0.2126 * red + 0.7152 * green + 0.0722 * blue
    z = 0.01932141 * red + 0.11916382 * green + 0.95034478 * blue
    vc = _VC
    r_c = 0.401288 * x + 0.650173 * y - 0.051461 * z
    g_c = -0.250268 * x + 1.204414 * y + 0.045854 * z
    b_c = -0.002079 * x + 0.048952 * y + 0.953127 * z
    adapted = []
    for value, d in zip((r_c, g_c, b_c), vc.rgb_d):
        discounted = d * value
        af = math.pow(vc.fl * abs(discounted) / 100.0, 0.42)
        adapted.append(_signum(discounted) * 400.0 * af / (af + 27.13))
    r_a, g_a, b_a = adapted
    a = (11.0 * r_a + -12.0 * g_a + b_a) / 11.0
    b = (r_a + g_a - 2.0 * b_a) / 9.0
    u = (20.0 * r_a + 20.0 * g_a + 21.0 * b_a) / 20.0
    p2 = (40.0 * r_a + 20.0 * g_a + b_a) / 20.0
    degrees = math.atan2(b, a) * 180.0 / math.pi
    hue = degrees + 360.0 if degrees < 0 else degrees - 360 if degrees >= 360 else degrees
    ac = p2 * vc.nbb
    j = 100.0 * math.pow(ac / vc.aw, vc.c * vc.z)
    hue_prime = hue + 360 if hue < 20.14 else hue
    e_hue = (1.0 / 4.0) * (math.cos(hue_prime * math.pi / 180.0 + 2.0) + 3.8)
    p1 = 50000.0 / 13.0 * e_hue * vc.nc * vc.ncb
    t = p1 * math.sqrt(a * a + b * b) / (u + 0.305)
    alpha = math.pow(t, 0.9) * math.pow(1.64 - math.pow(0.29, vc.n), 0.73)
    chroma = alpha * math.sqrt(j / 100.0)
    tone = 116.0 * _lab_f(_matrix_multiply((red, green, blue), _SRGB_TO_XYZ)[1] / 100.0) - 16.0
    return hue, chroma, tone


_CRITICAL_PLANES = tuple(_linearized(i + 0.5) for i in range(255))


def _sanitize_radians(angle: float) -> float:
    return math.fmod(angle + math.pi * 8, math.pi * 2)


def _chromatic_adaptation(component: float) -> float:
    af = math.pow(abs(component), 0.42)
    return _signum(component) * 400.0 * af / (af + 27.13)


def _hue_of(linrgb) -> float:
    scaled = _matrix_multiply(linrgb, _SCALED_DISCOUNT_FROM_LINRGB)
    r_a, g_a, b_a = (_chromatic_adaptation(c) for c in scaled)
    a = (11.0 * r_a + -12.0 * g_a + b_a) / 11.0
    b = (r_a + g_a - 2.0 * b_a) / 9.0
    return math.atan2(b, a)


def _cyclic(a: float, b: float, c: float) -> bool:
    return _sanitize_radians(b - a) < _sanitize_radians(c - a)


def _set_coordinate(source, coordinate: float, target, axis: int):
    t = (coordinate - source[axis]) / (target[axis] - source[axis])
    return [source[i] + (target[i] - source[i]) * t for i in range(3)]


def _nth_vertex(y: float, n: int):
    k_r, k_g, k_b = _Y_FROM_LINRGB
    coord_a = 0.0 if n % 4 <= 1 else 100.0
    coord_b = 0.0 if n % 2 == 0 else 100.0
    if n < 4:
        g, b = coord_a, coord_b
        r = (y - g * k_g - b * k_b) / k_r
        return [r, g, b] if 0.0 <= r <= 100.0 else [-1.0, -1.0, -1.0]
    if n < 8:
        b, r = coord_a, coord_b
        g = (y - r * k_r - b * k_b) / k_g
        return [r, g, b] if 0.0 <= g <= 100.0 else [-1.0, -1.0, -1.0]
    r, g = coord_a, coord_b
    b = (y - r * k_r - g * k_g) / k_b
    return [r, g, b] if 0.0 <= b <= 100.0 else [-1.0, -1.0, -1.0]


def _bisect_to_segment(y: float, target_hue: float):
    left = right = [-1.0, -1.0, -1.0]
    left_hue = right_hue = 0.0
    initialized = False
    uncut = True
    for n in range(12):
        mid = _nth_vertex(y, n)
        if mid[0] < 0:
            continue
        mid_hue = _hue_of(mid)
        if not initialized:
            left = right = mid
            left_hue = right_hue = mid_hue
            initialized = True
            continue
        if uncut or _cyclic(left_hue, mid_hue, right_hue):
            uncut = False
            if _cyclic(left_hue, target_hue, mid_hue):
                right, right_hue = mid, mid_hue
            else:
                left, left_hue = mid, mid_hue
    return left, right


def _bisect_to_limit(y: float, target_hue: float):
    left, right = _bisect_to_segment(y, target_hue)
    left_hue = _hue_of(left)
    for axis in range(3):
        if left[axis] != right[axis]:
            if left[axis] < right[axis]:
                l_plane = math.floor(_true_delinearized(left[axis]) - 0.5)
                r_plane = math.ceil(_true_delinearized(right[axis]) - 0.5)
            else:
                l_plane = math.ceil(_true_delinearized(left[axis]) - 0.5)
                r_plane = math.floor(_true_delinearized(right[axis]) - 0.5)
            for _ in range(8):
                if abs(r_plane - l_plane) <= 1:
                    break
                m_plane = math.floor((l_plane + r_plane) / 2.0)
                mid = _set_coordinate(left, _CRITICAL_PLANES[m_plane], right, axis)
                mid_hue = _hue_of(mid)
                if _cyclic(left_hue, target_hue, mid_hue):
                    right, r_plane = mid, m_plane
                else:
                    left, left_hue, l_plane = mid, mid_hue, m_plane
    return [(left[i] + right[i]) / 2 for i in range(3)]


def _inverse_chromatic_adaptation(adapted: float) -> float:
    adapted_abs = abs(adapted)
    base = max(0, 27.13 * adapted_abs / (400.0 - adapted_abs))
    return _signum(adapted) * math.pow(base, 1.0 / 0.42)


def _find_result_by_j(hue_radians: float, chroma: float, y: float):
    vc = _VC
    j = math.sqrt(y) * 11.0
    t_inner = 1 / math.pow(1.64 - math.pow(0.29, vc.n), 0.73)
    e_hue = 0.25 * (math.cos(hue_radians + 2.0) + 3.8)
    p1 = e_hue * (50000.0 / 13.0) * vc.nc * vc.ncb
    h_sin = math.sin(hue_radians)
    h_cos = math.cos(hue_radians)
    for iteration in range(5):
        j_normalized = j / 100.0
        alpha = 0.0 if chroma == 0.0 or j == 0.0 else chroma / math.sqrt(j_normalized)
        t = math.pow(alpha * t_inner, 1.0 / 0.9)
        ac = vc.aw * math.pow(j_normalized, 1.0 / vc.c / vc.z)
        p2 = ac / vc.nbb
        gamma = 23.0 * (p2 + 0.305) * t / (23.0 * p1 + 11 * t * h_cos + 108.0 * t * h_sin)
        a = gamma * h_cos
        b = gamma * h_sin
        r_a = (460.0 * p2 + 451.0 * a + 288.0 * b) / 1403.0
        g_a = (460.0 * p2 - 891.0 * a - 261.0 * b) / 1403.0
        b_a = (460.0 * p2 - 220.0 * a - 6300.0 * b) / 1403.0
        scaled = (_inverse_chromatic_adaptation(r_a), _inverse_chromatic_adaptation(g_a),
                  _inverse_chromatic_adaptation(b_a))
        linrgb = _matrix_multiply(scaled, _LINRGB_FROM_SCALED_DISCOUNT)
        if linrgb[0] < 0 or linrgb[1] < 0 or linrgb[2] < 0:
            return None
        k_r, k_g, k_b = _Y_FROM_LINRGB
        fnj = k_r * linrgb[0] + k_g * linrgb[1] + k_b * linrgb[2]
        if fnj <= 0:
            return None
        if iteration == 4 or abs(fnj - y) < 0.002:
            if linrgb[0] > 100.01 or linrgb[1] > 100.01 or linrgb[2] > 100.01:
                return None
            return _rgb_from_linrgb(linrgb)
        j = j - (fnj - y) * j / (2 * fnj)
    return None


@lru_cache(maxsize=None)
def solve(hue: float, chroma: float, lstar: float) -> tuple[int, int, int]:
    if chroma < 0.0001 or lstar < 0.0001 or lstar > 99.9999:
        return _rgb_from_lstar(lstar)
    hue_radians = _sanitize_degrees(hue) / 180 * math.pi
    y = y_from_lstar(lstar)
    exact = _find_result_by_j(hue_radians, chroma, y)
    if exact is not None and exact != (0, 0, 0):
        return exact
    return _rgb_from_linrgb(_bisect_to_limit(y, hue_radians))


class Hct:
    __slots__ = ("rgb", "hue", "chroma", "tone")

    def __init__(self, rgb: tuple[int, int, int]) -> None:
        self.rgb = rgb
        self.hue, self.chroma, self.tone = _cam(rgb)

    @staticmethod
    def of(hue: float, chroma: float, tone: float) -> "Hct":
        return Hct(solve(hue, chroma, tone))

    @staticmethod
    def from_hex(value: str) -> "Hct":
        value = value.lstrip("#")
        return Hct(tuple(int(value[i:i + 2], 16) for i in (0, 2, 4)))


def hex_from_rgb(rgb: tuple[int, int, int]) -> str:
    return "#{:02x}{:02x}{:02x}".format(*rgb)


def is_blue(hue: float) -> bool:
    return 250 <= hue < 270


def is_yellow(hue: float) -> bool:
    return 105 <= hue < 125


def is_cyan(hue: float) -> bool:
    return 170 <= hue < 207


class TonalPalette:

    def __init__(self, hue: float, chroma: float) -> None:
        self.hue = hue
        self.chroma = chroma
        self._cache: dict[int, tuple[int, int, int]] = {}

    def tone(self, tone: int) -> tuple[int, int, int]:
        if tone not in self._cache:
            if tone == 99 and is_yellow(self.hue):
                a, b = self.tone(98), self.tone(100)
                self._cache[tone] = tuple(_round((a[i] + b[i]) / 2) for i in range(3))
            else:
                self._cache[tone] = solve(self.hue, self.chroma, tone)
        return self._cache[tone]

    def hex(self, tone: int) -> str:
        return hex_from_rgb(self.tone(tone))


def _piecewise(hue: float, breakpoints, values) -> float:
    for i in range(min(len(breakpoints) - 1, len(values))):
        if breakpoints[i] <= hue < breakpoints[i + 1]:
            return _sanitize_degrees(values[i])
    return hue


def _rotated(hue: float, breakpoints, rotations) -> float:
    rotation = _piecewise(hue, breakpoints, rotations)
    if min(len(breakpoints) - 1, len(rotations)) <= 0:
        rotation = 0
    return _sanitize_degrees(hue + rotation)


def _expressive_neutral_hue(hue: float) -> float:
    return _rotated(hue, (0, 71, 124, 253, 278, 300, 360), (10, 0, 10, 0, 10, 0))


def _vibrant_neutral_hue(hue: float) -> float:
    return _rotated(hue, (0, 38, 105, 140, 333, 360), (-14, 10, -14, 10, -14))


def palettes(variant: str, hue: float, dark: bool) -> dict[str, TonalPalette]:
    if variant == MONOCHROME:
        return {name: TonalPalette(hue, 0.0) for name in ("primary", "secondary", "tertiary", "neutral",
                                                         "neutralVariant")} | {"error": TonalPalette(25.0, 84.0)}
    error_hue = _piecewise(hue, (0, 3, 13, 23, 33, 43, 153, 273, 360), (12, 22, 32, 12, 22, 32, 22, 12))
    if variant == NEUTRAL:
        return {
            "primary": TonalPalette(hue, 12 if is_blue(hue) else 8),
            "secondary": TonalPalette(hue, 6 if is_blue(hue) else 4),
            "tertiary": TonalPalette(_rotated(hue, (0, 38, 105, 161, 204, 278, 333, 360),
                                              (-32, 26, 10, -39, 24, -15, -32)), 20),
            "neutral": TonalPalette(hue, 1.4),
            "neutralVariant": TonalPalette(hue, 1.4 * 2.2),
            "error": TonalPalette(error_hue, 50),
        }
    if variant == TONAL_SPOT:
        return {
            "primary": TonalPalette(hue, 26 if dark else 32),
            "secondary": TonalPalette(hue, 16),
            "tertiary": TonalPalette(_rotated(hue, (0, 20, 71, 161, 333, 360), (-40, 48, -32, 40, -32)), 28),
            "neutral": TonalPalette(hue, 5),
            "neutralVariant": TonalPalette(hue, 5 * 1.7),
            "error": TonalPalette(error_hue, 60),
        }
    if variant == EXPRESSIVE:
        neutral_hue = _expressive_neutral_hue(hue)
        neutral_chroma = (6 if is_yellow(neutral_hue) else 14) if dark else 18
        return {
            "primary": TonalPalette(hue, 36 if dark else 48),
            "secondary": TonalPalette(_rotated(hue, (0, 105, 140, 204, 253, 278, 300, 333, 360),
                                               (-160, 155, -100, 96, -96, -156, -165, -160)), 16 if dark else 24),
            "tertiary": TonalPalette(_rotated(hue, (0, 105, 140, 204, 253, 278, 300, 333, 360),
                                              (-165, 160, -105, 101, -101, -160, -170, -165)), 48),
            "neutral": TonalPalette(neutral_hue, neutral_chroma),
            "neutralVariant": TonalPalette(neutral_hue,
                                           neutral_chroma * (1.6 if 105 <= neutral_hue < 125 else 2.3)),
            "error": TonalPalette(error_hue, 64),
        }
    if variant == VIBRANT:
        neutral_hue = _vibrant_neutral_hue(hue)
        return {
            "primary": TonalPalette(hue, 74),
            "secondary": TonalPalette(_rotated(hue, (0, 38, 105, 140, 333, 360), (-14, 10, -14, 10, -14)), 56),
            "tertiary": TonalPalette(_rotated(hue, (0, 38, 71, 105, 140, 161, 253, 333, 360),
                                              (-72, 35, 24, -24, 62, 50, 62, -72)), 56),
            "neutral": TonalPalette(neutral_hue, 28),
            "neutralVariant": TonalPalette(neutral_hue, 28 * 1.29),
            "error": TonalPalette(error_hue, 80),
        }
    raise ValueError(f"unknown style {variant!r}")


class ContrastCurve:
    __slots__ = ("low", "normal", "medium", "high")

    def __init__(self, low: float, normal: float, medium: float, high: float) -> None:
        self.low, self.normal, self.medium, self.high = low, normal, medium, high

    def get(self, level: float) -> float:
        if level <= -1.0:
            return self.low
        if level < 0.0:
            return _lerp(self.low, self.normal, (level - (-1)) / 1)
        if level < 0.5:
            return _lerp(self.normal, self.medium, (level - 0) / 0.5)
        if level < 1.0:
            return _lerp(self.medium, self.high, (level - 0.5) / 0.5)
        return self.high


_CURVES = {
    1.5: ContrastCurve(1.5, 1.5, 3, 5.5),
    3: ContrastCurve(3, 3, 4.5, 7),
    4.5: ContrastCurve(4.5, 4.5, 7, 11),
    6: ContrastCurve(6, 6, 7, 11),
    7: ContrastCurve(7, 7, 11, 21),
    9: ContrastCurve(9, 9, 11, 21),
    11: ContrastCurve(11, 11, 21, 21),
    21: ContrastCurve(21, 21, 21, 21),
}


def _curve(default: float) -> ContrastCurve:
    return _CURVES.get(default) or ContrastCurve(default, default, 7, 21)


def _ratio_of_ys(y1: float, y2: float) -> float:
    lighter = y1 if y1 > y2 else y2
    darker = y1 if lighter == y2 else y2
    return (lighter + 5.0) / (darker + 5.0)


def ratio_of_tones(a: float, b: float) -> float:
    return _ratio_of_ys(y_from_lstar(_clamp(0.0, 100.0, a)), y_from_lstar(_clamp(0.0, 100.0, b)))


def _lighter(tone: float, ratio: float) -> float:
    if tone < 0.0 or tone > 100.0:
        return -1.0
    dark_y = y_from_lstar(tone)
    light_y = ratio * (dark_y + 5.0) - 5.0
    real = _ratio_of_ys(light_y, dark_y)
    if real < ratio and abs(real - ratio) > 0.04:
        return -1
    value = lstar_from_y(light_y) + 0.4
    return -1 if value < 0 or value > 100 else value


def _darker(tone: float, ratio: float) -> float:
    if tone < 0.0 or tone > 100.0:
        return -1.0
    light_y = y_from_lstar(tone)
    dark_y = (light_y + 5.0) / ratio - 5.0
    real = _ratio_of_ys(light_y, dark_y)
    if real < ratio and abs(real - ratio) > 0.04:
        return -1
    value = lstar_from_y(dark_y) - 0.4
    return -1 if value < 0 or value > 100 else value


def _lighter_unsafe(tone: float, ratio: float) -> float:
    value = _lighter(tone, ratio)
    return 100.0 if value < 0.0 else value


def _darker_unsafe(tone: float, ratio: float) -> float:
    value = _darker(tone, ratio)
    return 0.0 if value < 0.0 else value


def _prefers_light(tone: float) -> bool:
    return _round(tone) < 60.0


def foreground_tone(bg: float, ratio: float) -> float:
    lighter = _lighter_unsafe(bg, ratio)
    darker = _darker_unsafe(bg, ratio)
    lighter_ratio = ratio_of_tones(lighter, bg)
    darker_ratio = ratio_of_tones(darker, bg)
    if _prefers_light(bg):
        negligible = abs(lighter_ratio - darker_ratio) < 0.1 and lighter_ratio < ratio and darker_ratio < ratio
        return lighter if lighter_ratio >= ratio or lighter_ratio >= darker_ratio or negligible else darker
    return darker if darker_ratio >= ratio or darker_ratio >= lighter_ratio else lighter


def _best_tone_for_chroma(hue: float, chroma: float, tone: float, decreasing: bool) -> float:
    answer = tone
    best = Hct.of(hue, chroma, answer).chroma
    while best < chroma:
        if tone < 0 or tone > 100:
            break
        tone += -1.0 if decreasing else 1.0
        candidate = Hct.of(hue, chroma, tone).chroma
        if best < candidate:
            best = candidate
            answer = tone
    return answer


def t_max_c(palette: TonalPalette, low: float = 0, high: float = 100, multiplier: float = 1) -> float:
    return _clamp(low, high, _best_tone_for_chroma(palette.hue, palette.chroma * multiplier, 100, True))


def t_min_c(palette: TonalPalette, low: float = 0, high: float = 100) -> float:
    return _clamp(low, high, _best_tone_for_chroma(palette.hue, palette.chroma, 0, False))


class Role:
    __slots__ = ("name", "palette", "tone", "background", "contrast", "pair", "multiplier", "is_background",
                 "second_background")

    def __init__(self, name, palette, tone=None, background=None, contrast=None, pair=None, multiplier=None,
                 is_background=False, second_background=None) -> None:
        self.name = name
        self.palette = palette
        self.background = background or (lambda s: None)
        self.tone = tone or (lambda s: self.background(s).get_tone(s) if self.background(s) else 50)
        self.contrast = contrast or (lambda s: None)
        self.pair = pair or (lambda s: None)
        self.multiplier = multiplier or (lambda s: 1)
        self.is_background = is_background
        self.second_background = second_background or (lambda s: None)

    def clone(self, name: str, tone=None) -> "Role":
        return Role(name, self.palette, tone or self.tone, self.background, self.contrast, self.pair,
                    self.multiplier, self.is_background, self.second_background)

    def get_tone(self, s: "DynamicScheme") -> float:
        key = (self.name, id(self))
        if key not in s.tones:
            s.tones[key] = _tone2021(s, self) if s.variant == MONOCHROME else _tone(s, self)
        return s.tones[key]

    def hex(self, s: "DynamicScheme") -> str:
        palette = self.palette(s)
        if s.variant == MONOCHROME:
            return hex_from_rgb(palette.tone(self.get_tone(s)))
        return hex_from_rgb(solve(palette.hue, palette.chroma * self.multiplier(s), self.get_tone(s)))


class Pair:
    __slots__ = ("a", "b", "delta", "polarity", "constraint", "stay_together")

    def __init__(self, a: Role, b: Role, delta: float, polarity: str, constraint: str = "",
                 stay_together: bool = True) -> None:
        self.a, self.b, self.delta, self.polarity, self.constraint = a, b, delta, polarity, constraint
        self.stay_together = stay_together


def _tone(s: "DynamicScheme", color: Role) -> float:
    pair = color.pair(s)
    if pair is not None:
        dark = s.dark
        absolute = -pair.delta if (pair.polarity == "darker" or (pair.polarity == "relative_lighter" and dark)
                                   or (pair.polarity == "relative_darker" and not dark)) else pair.delta
        am_a = color.name == pair.a.name
        self_role, ref_role = (pair.a, pair.b) if am_a else (pair.b, pair.a)
        self_tone = self_role.tone(s)
        ref_tone = ref_role.get_tone(s)
        relative = absolute * (1 if am_a else -1)
        if pair.constraint == "exact":
            self_tone = _clamp(0, 100, ref_tone + relative)
        elif pair.constraint == "nearer":
            if relative > 0:
                self_tone = _clamp(0, 100, _clamp(ref_tone, ref_tone + relative, self_tone))
            else:
                self_tone = _clamp(0, 100, _clamp(ref_tone + relative, ref_tone, self_tone))
        elif pair.constraint == "farther":
            if relative > 0:
                self_tone = _clamp(ref_tone + relative, 100, self_tone)
            else:
                self_tone = _clamp(0, ref_tone + relative, self_tone)
        background = color.background(s)
        curve = color.contrast(s)
        if background is not None and curve is not None:
            bg_tone = background.get_tone(s)
            wanted = curve.get(s.contrast)
            if not (ratio_of_tones(bg_tone, self_tone) >= wanted and s.contrast >= 0):
                self_tone = foreground_tone(bg_tone, wanted)
        if color.is_background and not color.name.endswith("_fixed_dim"):
            self_tone = _clamp(65, 100, self_tone) if self_tone >= 57 else _clamp(0, 49, self_tone)
        return self_tone

    answer = color.tone(s)
    background = color.background(s)
    curve = color.contrast(s)
    if background is None or curve is None:
        return answer
    bg_tone = background.get_tone(s)
    wanted = curve.get(s.contrast)
    if not (ratio_of_tones(bg_tone, answer) >= wanted and s.contrast >= 0):
        answer = foreground_tone(bg_tone, wanted)
    if color.is_background and not color.name.endswith("_fixed_dim"):
        answer = _clamp(65, 100, answer) if answer >= 57 else _clamp(0, 49, answer)
    return answer


def _tone2021(s: "DynamicScheme", color: Role) -> float:
    decreasing = s.contrast < 0
    pair = color.pair(s)
    if pair is not None:
        a_nearer = (pair.polarity == "nearer" or (pair.polarity == "lighter" and not s.dark)
                    or (pair.polarity == "darker" and s.dark))
        nearer, farther = (pair.a, pair.b) if a_nearer else (pair.b, pair.a)
        am_nearer = color.name == nearer.name
        expansion = 1 if s.dark else -1
        n_tone = nearer.tone(s)
        f_tone = farther.tone(s)
        background = color.background(s)
        n_curve = nearer.contrast(s)
        f_curve = farther.contrast(s)
        if background is not None and n_curve is not None and f_curve is not None:
            bg_tone = background.get_tone(s)
            n_contrast = n_curve.get(s.contrast)
            f_contrast = f_curve.get(s.contrast)
            if ratio_of_tones(bg_tone, n_tone) < n_contrast:
                n_tone = foreground_tone(bg_tone, n_contrast)
            if ratio_of_tones(bg_tone, f_tone) < f_contrast:
                f_tone = foreground_tone(bg_tone, f_contrast)
            if decreasing:
                n_tone = foreground_tone(bg_tone, n_contrast)
                f_tone = foreground_tone(bg_tone, f_contrast)
        if (f_tone - n_tone) * expansion < pair.delta:
            f_tone = _clamp(0, 100, n_tone + pair.delta * expansion)
            if not (f_tone - n_tone) * expansion >= pair.delta:
                n_tone = _clamp(0, 100, f_tone - pair.delta * expansion)
        if 50 <= n_tone < 60:
            if expansion > 0:
                n_tone = 60
                f_tone = max(f_tone, n_tone + pair.delta * expansion)
            else:
                n_tone = 49
                f_tone = min(f_tone, n_tone + pair.delta * expansion)
        elif 50 <= f_tone < 60:
            if pair.stay_together:
                if expansion > 0:
                    n_tone = 60
                    f_tone = max(f_tone, n_tone + pair.delta * expansion)
                else:
                    n_tone = 49
                    f_tone = min(f_tone, n_tone + pair.delta * expansion)
            else:
                f_tone = 60 if expansion > 0 else 49
        return n_tone if am_nearer else f_tone

    answer = color.tone(s)
    background = color.background(s)
    curve = color.contrast(s)
    if background is None or curve is None:
        return answer
    bg_tone = background.get_tone(s)
    wanted = curve.get(s.contrast)
    if ratio_of_tones(bg_tone, answer) < wanted:
        answer = foreground_tone(bg_tone, wanted)
    if decreasing:
        answer = foreground_tone(bg_tone, wanted)
    if color.is_background and 50 <= answer < 60:
        answer = 49 if ratio_of_tones(49, bg_tone) >= wanted else 60
    second = color.second_background(s)
    if second is None:
        return answer
    tone1, tone2 = background.get_tone(s), second.get_tone(s)
    upper, lower = max(tone1, tone2), min(tone1, tone2)
    if ratio_of_tones(upper, answer) >= wanted and ratio_of_tones(lower, answer) >= wanted:
        return answer
    light = _lighter(upper, wanted)
    dark = _darker(lower, wanted)
    available = [x for x in (light, dark) if x != -1]
    if _prefers_light(tone1) or _prefers_light(tone2):
        return 100 if light < 0 else light
    if len(available) == 1:
        return available[0]
    return 0 if dark < 0 else dark


def _by_variant(neutral, tonal_spot, expressive, vibrant, other=1):
    def pick(s):
        return {NEUTRAL: neutral, TONAL_SPOT: tonal_spot, EXPRESSIVE: expressive, VIBRANT: vibrant}.get(s.variant, other)
    return pick


def _surface_tone(dark_tone, yellow, vibrant, other):
    def tone(s):
        if s.dark:
            return dark_tone
        if is_yellow(s.neutral.hue):
            return yellow
        return vibrant if s.variant == VIBRANT else other
    return tone


def _surface_multiplier(neutral, tonal_spot, expressive_yellow, expressive, vibrant, when=None):
    def multiplier(s):
        if when is not None and when != s.dark:
            return 1
        if s.variant == EXPRESSIVE:
            return expressive_yellow if is_yellow(s.neutral.hue) else expressive
        return {NEUTRAL: neutral, TONAL_SPOT: tonal_spot, VIBRANT: vibrant}.get(s.variant, 1)
    return multiplier


def _on_surface_multiplier(s):
    if s.variant == NEUTRAL:
        return 2.2
    if s.variant == TONAL_SPOT:
        return 1.7
    if s.variant == EXPRESSIVE:
        return (3.0 if s.dark else 2.3) if is_yellow(s.neutral.hue) else 1.6
    return 1


class Spec2025:

    def __init__(self) -> None:
        n = lambda s: s.neutral
        p = lambda s: s.primary
        sec = lambda s: s.secondary
        t = lambda s: s.tertiary
        e = lambda s: s.error
        high = lambda s: self.surface_bright if s.dark else self.surface_dim
        fixed_curve = lambda s: _curve(1.5) if s.contrast > 0 else None

        self.surface = Role("surface", n, _surface_tone(4, 99, 97, 98), is_background=True)
        self.surface_dim = Role("surface_dim", n, _surface_tone(4, 90, 85, 87), is_background=True,
                                multiplier=_surface_multiplier(2.5, 1.7, 2.7, 1.75, 1.36, when=False))
        self.surface_bright = Role("surface_bright", n, _surface_tone(18, 99, 97, 98), is_background=True,
                                   multiplier=_surface_multiplier(2.5, 1.7, 2.7, 1.75, 1.36, when=True))
        self.surface_container_lowest = Role("surface_container_lowest", n, lambda s: 0 if s.dark else 100,
                                             is_background=True)
        self.surface_container_low = Role("surface_container_low", n, _surface_tone(6, 98, 95, 96),
                                          is_background=True,
                                          multiplier=_surface_multiplier(1.3, 1.25, 1.3, 1.15, 1.08))
        self.surface_container = Role("surface_container", n, _surface_tone(9, 96, 92, 94), is_background=True,
                                      multiplier=_surface_multiplier(1.6, 1.4, 1.6, 1.3, 1.15))
        self.surface_container_high = Role("surface_container_high", n, _surface_tone(12, 94, 90, 92),
                                           is_background=True,
                                           multiplier=_surface_multiplier(1.9, 1.5, 1.95, 1.45, 1.22))
        self.surface_container_highest = Role("surface_container_highest", n, _surface_tone(15, 92, 88, 90),
                                              is_background=True,
                                              multiplier=_surface_multiplier(2.2, 1.7, 2.3, 1.6, 1.29))
        self.on_surface = Role(
            "on_surface", n,
            lambda s: t_max_c(s.neutral, 0, 100, 1.1) if s.variant == VIBRANT else high(s).get_tone(s),
            background=high, contrast=lambda s: _curve(11) if s.dark else _curve(9),
            multiplier=_on_surface_multiplier)
        self.on_surface_variant = Role("on_surface_variant", n, background=high,
                                       contrast=lambda s: _curve(6) if s.dark else _curve(4.5),
                                       multiplier=_on_surface_multiplier)
        self.outline = Role("outline", n, background=high, contrast=lambda s: _curve(3),
                            multiplier=_on_surface_multiplier)
        self.outline_variant = Role("outline_variant", n, background=high, contrast=lambda s: _curve(1.5),
                                    multiplier=_on_surface_multiplier)
        self.inverse_surface = Role("inverse_surface", n, lambda s: 98 if s.dark else 4, is_background=True)
        self.inverse_on_surface = Role("inverse_on_surface", n, background=lambda s: self.inverse_surface,
                                       contrast=lambda s: _curve(7))

        def primary_tone(s):
            if s.variant == NEUTRAL:
                return 80 if s.dark else 40
            if s.variant == TONAL_SPOT:
                return 80 if s.dark else t_max_c(s.primary)
            if s.variant == EXPRESSIVE:
                hue = s.primary.hue
                return t_max_c(s.primary, 0, 25 if is_yellow(hue) else 88 if is_cyan(hue) else 98)
            return t_max_c(s.primary, 0, 88 if is_cyan(s.primary.hue) else 98)

        def primary_container_tone(s):
            if s.variant == NEUTRAL:
                return 30 if s.dark else 90
            if s.variant == TONAL_SPOT:
                return t_min_c(s.primary, 35, 93) if s.dark else t_max_c(s.primary, 0, 90)
            if s.variant == EXPRESSIVE:
                return (t_max_c(s.primary, 30, 93) if s.dark
                        else t_max_c(s.primary, 78, 88 if is_cyan(s.primary.hue) else 90))
            return (t_min_c(s.primary, 66, 93) if s.dark
                    else t_max_c(s.primary, 66, 88 if is_cyan(s.primary.hue) else 93))

        def secondary_tone(s):
            if s.variant == NEUTRAL:
                return t_min_c(s.secondary, 0, 98) if s.dark else t_max_c(s.secondary)
            if s.variant == VIBRANT:
                return t_max_c(s.secondary, 0, 90 if s.dark else 98)
            return 80 if s.dark else t_max_c(s.secondary)

        def secondary_container_tone(s):
            if s.variant == VIBRANT:
                return t_min_c(s.secondary, 30, 40) if s.dark else t_max_c(s.secondary, 84, 90)
            if s.variant == EXPRESSIVE:
                return 15 if s.dark else t_max_c(s.secondary, 90, 95)
            return 25 if s.dark else 90

        def tertiary_tone(s):
            if s.variant in (EXPRESSIVE, VIBRANT):
                return t_max_c(s.tertiary, 0, 88 if is_cyan(s.tertiary.hue) else 98 if s.dark else 100)
            return t_max_c(s.tertiary, 0, 98) if s.dark else t_max_c(s.tertiary)

        def tertiary_container_tone(s):
            if s.variant == NEUTRAL:
                return t_max_c(s.tertiary, 0, 93) if s.dark else t_max_c(s.tertiary, 0, 96)
            if s.variant == TONAL_SPOT:
                return t_max_c(s.tertiary, 0, 93 if s.dark else 100)
            if s.variant == EXPRESSIVE:
                return t_max_c(s.tertiary, 75, 88 if is_cyan(s.tertiary.hue) else 93 if s.dark else 100)
            return t_max_c(s.tertiary, 0, 93) if s.dark else t_max_c(s.tertiary, 72, 100)

        def accent(name, palette, tone, container_name, container_tone, on_container_curve):
            container = Role(f"{name}_container", palette, container_tone, background=high,
                             contrast=fixed_curve, is_background=True)
            role = Role(name, palette, tone, background=high, contrast=lambda s: _curve(4.5), is_background=True,
                        pair=lambda s: Pair(container, role, 5, "relative_lighter", "farther"))
            on_role = Role(f"on_{name}", palette, background=lambda s: role, contrast=lambda s: _curve(6))
            on_container = Role(f"on_{name}_container", palette, background=lambda s: container,
                                contrast=lambda s: _curve(on_container_curve))
            return role, on_role, container, on_container

        def fixed(name, palette, container):
            role = Role(f"{name}_fixed", palette, lambda s: container.get_tone(s.light_standard()),
                        background=high, contrast=fixed_curve, is_background=True)
            dim = Role(f"{name}_fixed_dim", palette, lambda s: role.get_tone(s), is_background=True,
                       pair=lambda s: Pair(dim, role, 5, "darker", "exact"))
            on_fixed = Role(f"on_{name}_fixed", palette, background=lambda s: dim, contrast=lambda s: _curve(7))
            on_variant = Role(f"on_{name}_fixed_variant", palette, background=lambda s: dim,
                              contrast=lambda s: _curve(4.5))
            return role, dim, on_fixed, on_variant

        (self.primary, self.on_primary, self.primary_container,
         self.on_primary_container) = accent("primary", p, primary_tone, "primary_container",
                                             primary_container_tone, 6)
        (self.secondary, self.on_secondary, self.secondary_container,
         self.on_secondary_container) = accent("secondary", sec, secondary_tone, "secondary_container",
                                               secondary_container_tone, 6)
        (self.tertiary, self.on_tertiary, self.tertiary_container,
         self.on_tertiary_container) = accent("tertiary", t, tertiary_tone, "tertiary_container",
                                              tertiary_container_tone, 6)
        (self.error, self.on_error, self.error_container,
         self.on_error_container) = accent(
            "error", e, lambda s: t_min_c(s.error, 0, 98) if s.dark else t_max_c(s.error),
            "error_container", lambda s: t_min_c(s.error, 30, 93) if s.dark else t_max_c(s.error, 0, 90), 4.5)
        (self.primary_fixed, self.primary_fixed_dim, self.on_primary_fixed,
         self.on_primary_fixed_variant) = fixed("primary", p, self.primary_container)
        (self.secondary_fixed, self.secondary_fixed_dim, self.on_secondary_fixed,
         self.on_secondary_fixed_variant) = fixed("secondary", sec, self.secondary_container)
        (self.tertiary_fixed, self.tertiary_fixed_dim, self.on_tertiary_fixed,
         self.on_tertiary_fixed_variant) = fixed("tertiary", t, self.tertiary_container)
        self.inverse_primary = Role("inverse_primary", p, lambda s: t_max_c(s.primary),
                                    background=lambda s: self.inverse_surface, contrast=lambda s: _curve(6))
        self.surface_variant = self.surface_container_highest.clone("surface_variant")
        self.surface_tint = self.primary.clone("surface_tint")
        self.background = self.surface.clone("background")
        self.on_background = self.on_surface.clone("on_background", lambda s: self.on_surface.get_tone(s))
        self.scrim = Role("scrim", n, lambda s: 0)
        self.shadow = Role("shadow", n, lambda s: 0)


class Spec2021Monochrome:

    def __init__(self) -> None:
        n = lambda s: s.neutral
        nv = lambda s: s.neutral_variant
        p = lambda s: s.primary
        sec = lambda s: s.secondary
        t = lambda s: s.tertiary
        e = lambda s: s.error
        high = lambda s: self.surface_bright if s.dark else self.surface_dim
        c = ContrastCurve
        by_dark = lambda dark, light: (lambda s: dark if s.dark else light)
        curve_tone = lambda dark, light: (lambda s: (dark.get(s.contrast) if isinstance(dark, c) else dark)
                                          if s.dark else (light.get(s.contrast) if isinstance(light, c) else light))

        self.background = Role("background", n, by_dark(6, 98), is_background=True)
        self.on_background = Role("on_background", n, by_dark(90, 10), background=lambda s: self.background,
                                  contrast=lambda s: c(3, 3, 4.5, 7))
        self.surface = Role("surface", n, by_dark(6, 98), is_background=True)
        self.surface_dim = Role("surface_dim", n, curve_tone(6, c(87, 87, 80, 75)), is_background=True)
        self.surface_bright = Role("surface_bright", n, curve_tone(c(24, 24, 29, 34), 98), is_background=True)
        self.surface_container_lowest = Role("surface_container_lowest", n, curve_tone(c(4, 4, 2, 0), 100),
                                             is_background=True)
        self.surface_container_low = Role("surface_container_low", n,
                                          curve_tone(c(10, 10, 11, 12), c(96, 96, 96, 95)), is_background=True)
        self.surface_container = Role("surface_container", n, curve_tone(c(12, 12, 16, 20), c(94, 94, 92, 90)),
                                      is_background=True)
        self.surface_container_high = Role("surface_container_high", n,
                                           curve_tone(c(17, 17, 21, 25), c(92, 92, 88, 85)), is_background=True)
        self.surface_container_highest = Role("surface_container_highest", n,
                                              curve_tone(c(22, 22, 26, 30), c(90, 90, 84, 80)), is_background=True)
        self.on_surface = Role("on_surface", n, by_dark(90, 10), background=high,
                               contrast=lambda s: c(4.5, 7, 11, 21))
        self.surface_variant = Role("surface_variant", nv, by_dark(30, 90), is_background=True)
        self.on_surface_variant = Role("on_surface_variant", nv, by_dark(80, 30), background=high,
                                       contrast=lambda s: c(3, 4.5, 7, 11))
        self.inverse_surface = Role("inverse_surface", n, by_dark(90, 20), is_background=True)
        self.inverse_on_surface = Role("inverse_on_surface", n, by_dark(20, 95),
                                       background=lambda s: self.inverse_surface,
                                       contrast=lambda s: c(4.5, 7, 11, 21))
        self.outline = Role("outline", nv, by_dark(60, 50), background=high, contrast=lambda s: c(1.5, 3, 4.5, 7))
        self.outline_variant = Role("outline_variant", nv, by_dark(30, 80), background=high,
                                    contrast=lambda s: c(1, 1, 3, 4.5))
        self.shadow = Role("shadow", n, lambda s: 0)
        self.scrim = Role("scrim", n, lambda s: 0)
        self.surface_tint = Role("surface_tint", p, by_dark(80, 40), is_background=True)

        def accent(name, palette, tone, on_tone, container_tone, on_container_tone):
            role = Role(name, palette, tone, background=high, contrast=lambda s: c(3, 4.5, 7, 7),
                        is_background=True, pair=lambda s: Pair(container, role, 10, "nearer", stay_together=False))
            container = Role(f"{name}_container", palette, container_tone, background=high,
                             contrast=lambda s: c(1, 1, 3, 4.5), is_background=True,
                             pair=lambda s: Pair(container, role, 10, "nearer", stay_together=False))
            on_role = Role(f"on_{name}", palette, on_tone, background=lambda s: role,
                           contrast=lambda s: c(4.5, 7, 11, 21))
            on_container = Role(f"on_{name}_container", palette, on_container_tone,
                                background=lambda s: container, contrast=lambda s: c(3, 4.5, 7, 11))
            return role, on_role, container, on_container

        def fixed(name, palette, fixed_tone, dim_tone, on_tone, on_variant_tone):
            role = Role(f"{name}_fixed", palette, lambda s: fixed_tone, background=high,
                        contrast=lambda s: c(1, 1, 3, 4.5), is_background=True,
                        pair=lambda s: Pair(role, dim, 10, "lighter", stay_together=True))
            dim = Role(f"{name}_fixed_dim", palette, lambda s: dim_tone, background=high,
                       contrast=lambda s: c(1, 1, 3, 4.5), is_background=True,
                       pair=lambda s: Pair(role, dim, 10, "lighter", stay_together=True))
            on_fixed = Role(f"on_{name}_fixed", palette, lambda s: on_tone, background=lambda s: dim,
                            second_background=lambda s: role, contrast=lambda s: c(4.5, 7, 11, 21))
            on_variant = Role(f"on_{name}_fixed_variant", palette, lambda s: on_variant_tone,
                              background=lambda s: dim, second_background=lambda s: role,
                              contrast=lambda s: c(3, 4.5, 7, 11))
            return role, dim, on_fixed, on_variant

        (self.primary, self.on_primary, self.primary_container,
         self.on_primary_container) = accent("primary", p, by_dark(100, 0), by_dark(10, 90), by_dark(85, 25),
                                             by_dark(0, 100))
        (self.secondary, self.on_secondary, self.secondary_container,
         self.on_secondary_container) = accent("secondary", sec, by_dark(80, 40), by_dark(10, 100),
                                               by_dark(30, 85), by_dark(90, 10))
        (self.tertiary, self.on_tertiary, self.tertiary_container,
         self.on_tertiary_container) = accent("tertiary", t, by_dark(90, 25), by_dark(10, 90), by_dark(60, 49),
                                              by_dark(0, 100))
        (self.error, self.on_error, self.error_container,
         self.on_error_container) = accent("error", e, by_dark(80, 40), by_dark(20, 100), by_dark(30, 90),
                                           by_dark(90, 10))
        self.inverse_primary = Role("inverse_primary", p, by_dark(40, 80), background=lambda s: self.inverse_surface,
                                    contrast=lambda s: c(3, 4.5, 7, 7))
        (self.primary_fixed, self.primary_fixed_dim, self.on_primary_fixed,
         self.on_primary_fixed_variant) = fixed("primary", p, 40.0, 30.0, 100.0, 90.0)
        (self.secondary_fixed, self.secondary_fixed_dim, self.on_secondary_fixed,
         self.on_secondary_fixed_variant) = fixed("secondary", sec, 80.0, 70.0, 10.0, 25.0)
        (self.tertiary_fixed, self.tertiary_fixed_dim, self.on_tertiary_fixed,
         self.on_tertiary_fixed_variant) = fixed("tertiary", t, 40.0, 30.0, 100.0, 90.0)


ROLE_NAMES = (
    "primary", "onPrimary", "primaryContainer", "onPrimaryContainer", "inversePrimary", "primaryFixed",
    "primaryFixedDim", "onPrimaryFixed", "onPrimaryFixedVariant", "secondary", "onSecondary", "secondaryContainer",
    "onSecondaryContainer", "secondaryFixed", "secondaryFixedDim", "onSecondaryFixed", "onSecondaryFixedVariant",
    "tertiary", "onTertiary", "tertiaryContainer", "onTertiaryContainer", "tertiaryFixed", "tertiaryFixedDim",
    "onTertiaryFixed", "onTertiaryFixedVariant", "error", "onError", "errorContainer", "onErrorContainer",
    "background", "onBackground", "surface", "onSurface", "surfaceDim", "surfaceBright", "surfaceContainerLowest",
    "surfaceContainerLow", "surfaceContainer", "surfaceContainerHigh", "surfaceContainerHighest", "surfaceVariant",
    "onSurfaceVariant", "outline", "outlineVariant", "inverseSurface", "inverseOnSurface", "scrim", "shadow",
    "surfaceTint",
)


def _snake(name: str) -> str:
    return "".join("_" + c.lower() if c.isupper() else c for c in name)


class DynamicScheme:

    def __init__(self, source: Hct, variant: str, dark: bool, contrast: float = 0.0,
                 palettes_: dict[str, TonalPalette] | None = None) -> None:
        self.source = source
        self.variant = variant
        self.dark = dark
        self.contrast = contrast
        found = palettes_ or palettes(variant, source.hue, dark)
        self.primary = found["primary"]
        self.secondary = found["secondary"]
        self.tertiary = found["tertiary"]
        self.neutral = found["neutral"]
        self.neutral_variant = found["neutralVariant"]
        self.error = found["error"]
        self.tones: dict = {}

    def palettes(self) -> dict[str, TonalPalette]:
        return {"primary": self.primary, "secondary": self.secondary, "tertiary": self.tertiary,
                "neutral": self.neutral, "neutralVariant": self.neutral_variant, "error": self.error}

    def light_standard(self) -> "DynamicScheme":
        return DynamicScheme(self.source, self.variant, False, 0.0, self.palettes())

    def roles(self) -> dict[str, str]:
        spec = _SPEC_2021 if self.variant == MONOCHROME else _SPEC
        return {name: getattr(spec, _snake(name)).hex(self) for name in ROLE_NAMES}


_SPEC = Spec2025()
_SPEC_2021 = Spec2021Monochrome()


def source_hct(seed: str) -> Hct:
    hct = Hct.from_hex(seed)
    return Hct(GOOGLE_BLUE) if hct.chroma < 5 else hct


SHADES = ((10, 99), (50, 95), (100, 90), (200, 80), (300, 70), (400, 60), (500, 50), (600, 40), (700, 30),
          (800, 20), (900, 10))
KERNORA_ROLES = (
    "primary", "onPrimary", "primaryContainer", "onPrimaryContainer", "inversePrimary", "primaryFixed",
    "onPrimaryFixed", "secondary", "onSecondary", "secondaryContainer", "onSecondaryContainer", "tertiary",
    "onTertiary", "tertiaryContainer", "onTertiaryContainer", "error", "onError", "errorContainer",
    "onErrorContainer", "background", "onBackground", "surface", "onSurface", "surfaceDim", "surfaceBright",
    "surfaceContainerLowest", "surfaceContainerLow", "surfaceContainer", "surfaceContainerHigh",
    "surfaceContainerHighest", "surfaceVariant", "onSurfaceVariant", "outline", "outlineVariant", "inverseSurface",
    "inverseOnSurface", "scrim", "shadow",
)


def _highest_surface(s: DynamicScheme) -> Role:
    spec = _SPEC_2021 if s.variant == MONOCHROME else _SPEC
    return spec.surface_bright if s.dark else spec.surface_dim


_POSITIVE = Role("positive", lambda s: TonalPalette(145.0, 50.0), lambda s: 80 if s.dark else 40,
                 background=_highest_surface, contrast=lambda s: _curve(4.5))
_NEUTRAL_YELLOW = Role("neutral_yellow", lambda s: TonalPalette(75.0, 60.0), lambda s: 80 if s.dark else 40,
                       background=_highest_surface, contrast=lambda s: _curve(4.5))


def capped(palettes_: dict[str, TonalPalette], chroma: float) -> dict[str, TonalPalette]:
    limits = {"primary": chroma, "secondary": chroma / 2, "tertiary": chroma, "neutral": chroma / 4,
              "neutralVariant": chroma / 2}
    return {name: TonalPalette(palette.hue, min(palette.chroma, limits[name])) if name in limits else palette
            for name, palette in palettes_.items()}


def scheme(seed: str, dark: bool, contrast: float = 0.0, style: str = DEFAULT_STYLE,
           chroma: float | None = None) -> DynamicScheme:
    if chroma is not None and chroma <= 0:
        style = MONOCHROME
    source = Hct.from_hex(seed) if chroma is not None else source_hct(seed)
    found = palettes(style, source.hue, dark)
    if chroma is not None and style == TONAL_SPOT:
        found = capped(found, chroma)
    return DynamicScheme(source, style, dark, contrast, found)


def kernora_roles(seed: str, dark: bool, contrast: float = 0.0, style: str = DEFAULT_STYLE,
                  chroma: float | None = None) -> dict[str, str]:
    s = scheme(seed, dark, contrast, style, chroma)
    spec = _SPEC_2021 if s.variant == MONOCHROME else _SPEC
    roles = {name: getattr(spec, _snake(name)).hex(s) for name in KERNORA_ROLES}
    roles["positive"] = _POSITIVE.hex(s)
    roles["negative"] = roles["error"]
    roles["neutralYellow"] = _NEUTRAL_YELLOW.hex(s)
    families = (("accent1", s.primary), ("accent2", s.secondary), ("accent3", s.tertiary), ("neutral1", s.neutral),
                ("neutral2", s.neutral_variant))
    for family, palette in families:
        for shade, tone in SHADES:
            roles[f"{family}_{shade}"] = palette.hex(tone)
    return roles
