
from __future__ import annotations

import os
import re

import m3color
import m3dynamic

COLOURS = {
    "kernora": {"seed": "#ff6a1e", "en": "Kernora", "ru": "Kernora"},
    "red": {"seed": "#f44336", "en": "Red", "ru": "Красный"},
    "pink": {"seed": "#e91e63", "en": "Pink", "ru": "Розовый"},
    "purple": {"seed": "#9c27b0", "en": "Purple", "ru": "Фиолетовый"},
    "deep-purple": {"seed": "#673ab7", "en": "Deep purple", "ru": "Тёмно-фиолетовый"},
    "indigo": {"seed": "#3f51b5", "en": "Indigo", "ru": "Индиго"},
    "blue": {"seed": "#2196f3", "en": "Blue", "ru": "Синий"},
    "light-blue": {"seed": "#03a9f4", "en": "Light blue", "ru": "Голубой"},
    "cyan": {"seed": "#00bcd4", "en": "Cyan", "ru": "Бирюзовый"},
    "teal": {"seed": "#009688", "en": "Teal", "ru": "Сине-зелёный"},
    "green": {"seed": "#4caf50", "en": "Green", "ru": "Зелёный"},
    "light-green": {"seed": "#8bc34a", "en": "Light green", "ru": "Светло-зелёный"},
    "lime": {"seed": "#cddc39", "en": "Lime", "ru": "Лаймовый"},
    "yellow": {"seed": "#ffeb3b", "en": "Yellow", "ru": "Жёлтый"},
    "amber": {"seed": "#ffc107", "en": "Amber", "ru": "Янтарный"},
    "orange": {"seed": "#ff9800", "en": "Orange", "ru": "Оранжевый"},
    "deep-orange": {"seed": "#ff5722", "en": "Deep orange", "ru": "Тёмно-оранжевый"},
    "brown": {"seed": "#795548", "chroma": 24.0, "tint": 0.55, "en": "Brown", "ru": "Коричневый"},
    "grey": {"seed": "#9e9e9e", "chroma": 0.0, "tint": 0.1, "en": "Grey", "ru": "Серый"},
    "blue-grey": {"seed": "#607d8b", "chroma": 16.0, "tint": 0.4, "en": "Blue grey", "ru": "Сине-серый"},
}
DEFAULT_COLOUR = "kernora"
PRESETS = tuple(COLOURS)
CUSTOM_PATTERN = re.compile(r"custom-(\d{1,3})")
STYLES = {
    m3dynamic.NEUTRAL: {"en": "Neutral", "ru": "Нейтральная"},
    m3dynamic.TONAL_SPOT: {"en": "Soft", "ru": "Мягкая"},
    m3dynamic.VIBRANT: {"en": "Bright", "ru": "Яркая"},
    m3dynamic.EXPRESSIVE: {"en": "Bold", "ru": "Насыщенная"},
}
VARIANT_PATTERN = re.compile(r"(?P<base>.+)-(?P<style>spritz|vibrant|expressive)")


def custom_seed(hue: float) -> str:
    return m3dynamic.hex_from_rgb(m3dynamic.solve(hue % 360.0, 100.0, 80.0))


def custom_colour(name: str) -> dict | None:
    match = CUSTOM_PATTERN.fullmatch(name)
    if not match or int(match.group(1)) > 359 or name != f"custom-{int(match.group(1))}":
        return None
    return {"seed": custom_seed(int(match.group(1))), "en": "Your color", "ru": "Ваш цвет"}


def nearest_preset(seed: str) -> str:
    hue = m3color.Hct.from_hex(seed).hue

    def distance(name: str) -> float:
        gap = abs(m3color.Hct.from_hex(COLOURS[name]["seed"]).hue - hue) % 360.0
        return min(gap, 360.0 - gap)

    return min((name for name, info in COLOURS.items() if "chroma" not in info and name in PRESETS), key=distance)


def base_colour(name: str) -> dict | None:
    return COLOURS.get(name) or custom_colour(name)


def has_styles(name: str) -> bool:
    info = base_colour(name)
    return info is not None and info.get("chroma", 1.0) > 0.0


def colour_variant(name: str) -> tuple[str, str] | None:
    if base_colour(name):
        return name, m3dynamic.TONAL_SPOT
    match = VARIANT_PATTERN.fullmatch(name)
    if match and has_styles(match["base"]):
        return match["base"], match["style"]
    return None


def variant_name(base: str, style: str) -> str:
    return base if style == m3dynamic.TONAL_SPOT else f"{base}-{style}"


STYLE_ROLES = ("surfaceBright", "surfaceDim", "onSurface", "onSurfaceVariant", "primary", "onPrimary",
               "secondaryContainer", "onSecondaryContainer", "tertiary", "primaryFixed", "secondaryFixed",
               "tertiaryFixed", "onPrimaryFixedVariant", "primaryContainer", "onPrimaryContainer", "surfaceContainerHighest",
               "outline")


def style_roles(base: str, style: str, dark: bool) -> str:
    info = base_colour(base)
    roles = m3dynamic.scheme(info["seed"], dark, 0.0, style, info.get("chroma")).roles()
    return "".join(roles[name].lstrip("#") for name in STYLE_ROLES)


COLOUR = os.environ.get("KERNORA_COLOUR", DEFAULT_COLOUR)
if not colour_variant(COLOUR):
    raise SystemExit(f"KERNORA_COLOUR must be one of {tuple(COLOURS)}, not {COLOUR!r}")
BASE_COLOUR, STYLE = colour_variant(COLOUR)
if COLOUR not in COLOURS:
    info = dict(base_colour(BASE_COLOUR))
    if STYLE != m3dynamic.TONAL_SPOT:
        info["en"] = f"{info['en']} {STYLES[STYLE]['en']}"
        info["ru"] = f"{info['ru']} · {STYLES[STYLE]['ru']}"
    COLOURS[COLOUR] = info

SEED = COLOURS[COLOUR]["seed"]
SEED_CHROMA = COLOURS[COLOUR].get("chroma")
WALLPAPER_TINT = COLOURS[COLOUR].get("tint", 1.0)
COLOUR_SUFFIX = "" if COLOUR == DEFAULT_COLOUR else "".join(part.capitalize() for part in COLOUR.split("-"))
COLOUR_SLUG = "" if COLOUR == DEFAULT_COLOUR else f"-{COLOUR}"
COLOUR_LABEL = "" if COLOUR == DEFAULT_COLOUR else f" {COLOURS[COLOUR]['en']}"
COLOUR_LABEL_RU = "" if COLOUR == DEFAULT_COLOUR else f" · {COLOURS[COLOUR]['ru']}"

SCHEME_NAME = "Kernora"


GENERATIONS = ("md1", "md2", "md3")
DEFAULT_GENERATION = "md3"
GENERATION = os.environ.get("KERNORA_GENERATION", DEFAULT_GENERATION)
if GENERATION not in GENERATIONS:
    raise SystemExit(f"KERNORA_GENERATION must be one of {GENERATIONS}, not {GENERATION!r}")

GENERATION_SUFFIX = {"md1": "MD1", "md2": "MD2", "md3": ""}

CONTRASTS = tuple(m3color.CONTRAST_LEVELS)
DEFAULT_CONTRAST = "standard"
CONTRAST = os.environ.get("KERNORA_CONTRAST", DEFAULT_CONTRAST)
if CONTRAST not in CONTRASTS:
    raise SystemExit(f"KERNORA_CONTRAST must be one of {CONTRASTS}, not {CONTRAST!r}")
CONTRAST_SUFFIX = {"standard": "", "medium": "MediumContrast", "high": "HighContrast"}
CONTRAST_SLUG = {"standard": "", "medium": "-mediumcontrast", "high": "-highcontrast"}
CONTRAST_LABEL = {"standard": "", "medium": " Medium contrast", "high": " High contrast"}
CONTRAST_LABEL_RU = {"standard": "", "medium": ", средняя контрастность", "high": ", высокая контрастность"}
GENERATION_TITLE = {"md1": "Material Design 1", "md2": "Material Design 2", "md3": "Material 3"}
GENERATION_LABEL = {"md1": " MD1", "md2": " MD2", "md3": ""}

CLASSIC_ACCENT_HUE = 305.0


def _hct(hue: float, chroma: float, tone: float) -> str:
    return m3color.hex_from_rgb(m3color.rgb_from_hct(hue, chroma, tone))


def _blend(base: str, over: str, amount: float) -> str:
    a = m3color.rgb_from_hex(base)
    b = m3color.rgb_from_hex(over)
    return m3color.hex_from_rgb(tuple(round(a[i] + (b[i] - a[i]) * amount) for i in range(3)))


def _luminance(colour: str) -> float:
    def channel(value: int) -> float:
        value /= 255.0
        return value / 12.92 if value <= 0.03928 else ((value + 0.055) / 1.055) ** 2.4
    red, green, blue = m3color.rgb_from_hex(colour)
    return 0.2126 * channel(red) + 0.7152 * channel(green) + 0.0722 * channel(blue)


def contrast(first: str, second: str) -> float:
    lighter, darker = sorted((_luminance(first), _luminance(second)), reverse=True)
    return (lighter + 0.05) / (darker + 0.05)


def _legible(colour: str, backgrounds: tuple[str, ...], minimum: float) -> str:
    if all(contrast(colour, background) >= minimum for background in backgrounds):
        return colour
    hct = m3color.Hct.from_hex(colour)
    step = -1.0 if _luminance(backgrounds[0]) > 0.18 else 1.0
    tone = hct.tone
    while 0.0 < tone + step < 100.0:
        tone += step
        candidate = _hct(hct.hue, hct.chroma, tone)
        if all(contrast(candidate, background) >= minimum for background in backgrounds):
            return candidate
    return "#000000" if step < 0 else "#ffffff"


def _ink(colour: str) -> str:
    return max(("#ffffff", "#212121"), key=lambda ink: contrast(ink, colour))


def _filled(colour: str) -> tuple[str, str]:
    ink = _ink(colour)
    if contrast(ink, colour) >= 4.5:
        return colour, ink
    return _legible(colour, ("#ffffff",), 4.5), "#ffffff"


def _classic_scheme(generation: str, dark: bool) -> dict[str, str]:
    seed = m3color.Hct.from_hex(SEED)
    hue, chroma = seed.hue, seed.chroma
    accent = CLASSIC_ACCENT_HUE
    tonal = m3color.Scheme(SEED, dark=dark, chroma=SEED_CHROMA).roles()

    if generation == "md1":
        if dark:
            surfaces = ("#303030", "#212121", "#383838", "#424242", "#484848", "#505050")
            on_surface, on_variant = "#ffffff", "#bdbdbd"
            outline, outline_variant = "#8a8a8a", "#4f4f4f"
        else:
            surfaces = ("#fafafa", "#ffffff", "#ffffff", "#ffffff", "#f5f5f5", "#eeeeee")
            on_surface, on_variant = "#212121", "#6b6b6b"
            outline, outline_variant = "#bdbdbd", "#e0e0e0"
        selection = "#505050" if dark else "#e8e8e8"
        primary, on_primary = _filled(_legible(SEED, (surfaces[0], surfaces[4], selection), 3.0))
        secondary, on_secondary = _filled(_legible(_hct(accent, 80.0, 70.0 if dark else 55.0),
                                                   (surfaces[0], surfaces[4]), 3.0))
        on_selection = _legible(primary, (selection,), 4.5)
        error = "#ef5350" if dark else "#d32f2f"
        on_error = _ink(error)
        inverse, on_inverse = "#323232", "#ffffff"
    else:
        if dark:
            base = "#121212"
            surfaces = (base, "#0b0b0b", _blend(base, "#ffffff", 0.05), _blend(base, "#ffffff", 0.07),
                        _blend(base, "#ffffff", 0.09), _blend(base, "#ffffff", 0.12))
            on_surface, on_variant = _blend(base, "#ffffff", 0.87), _blend(base, "#ffffff", 0.60)
            outline, outline_variant = _blend(base, "#ffffff", 0.38), _blend(base, "#ffffff", 0.12)
            primary = _hct(hue, min(chroma, 45.0), 80.0)
            on_primary = "#000000"
            secondary = _hct(accent, 40.0, 80.0)
            on_secondary = "#000000"
            selection = _blend(base, primary, 0.16)
            on_selection = primary
            error, on_error = "#cf6679", "#000000"
            inverse, on_inverse = _blend(base, "#ffffff", 0.87), base
        else:
            base = "#ffffff"
            surfaces = (base, "#ffffff", "#fafafa", "#f5f5f5", "#eeeeee", "#e8e8e8")
            on_surface, on_variant = _blend(base, "#000000", 0.87), _blend(base, "#000000", 0.60)
            outline, outline_variant = _blend(base, "#000000", 0.38), _blend(base, "#000000", 0.12)
            primary = _hct(hue, chroma, 45.0)
            on_primary = "#ffffff"
            secondary = _hct(accent, 60.0, 45.0)
            on_secondary = "#ffffff"
            selection = _blend(base, primary, 0.12)
            on_selection = _hct(hue, chroma, 35.0)
            error, on_error = "#b00020", "#ffffff"
            inverse, on_inverse = "#323232", "#ffffff"

    surface, lowest, low, container, high, highest = surfaces
    return {
        "primary": primary,
        "onPrimary": on_primary,
        "primaryContainer": _blend(surface, primary, 0.16 if dark else 0.12),
        "onPrimaryContainer": _legible(primary if dark else _hct(hue, chroma, 30.0),
                                       (_blend(surface, primary, 0.16 if dark else 0.12),), 4.5),
        "inversePrimary": _hct(hue, chroma, 40.0 if dark else 80.0),
        "primaryFixed": _hct(hue, chroma, 90.0),
        "onPrimaryFixed": _hct(hue, chroma, 10.0),
        "secondary": secondary,
        "onSecondary": on_secondary,
        "secondaryContainer": selection,
        "onSecondaryContainer": on_selection,
        "tertiary": secondary,
        "onTertiary": on_secondary,
        "tertiaryContainer": _blend(surface, secondary, 0.16 if dark else 0.12),
        "onTertiaryContainer": _legible(secondary if dark else _hct(accent, 60.0, 30.0),
                                        (_blend(surface, secondary, 0.16 if dark else 0.12),), 4.5),
        "error": error,
        "onError": on_error,
        "errorContainer": _blend(surface, error, 0.16 if dark else 0.12),
        "onErrorContainer": _legible(error, (_blend(surface, error, 0.16 if dark else 0.12),), 4.5),
        "background": surface,
        "onBackground": on_surface,
        "surface": surface,
        "onSurface": on_surface,
        "surfaceDim": surface if dark else surfaces[5],
        "surfaceBright": highest if dark else "#ffffff",
        "surfaceContainerLowest": lowest,
        "surfaceContainerLow": low,
        "surfaceContainer": container,
        "surfaceContainerHigh": high,
        "surfaceContainerHighest": highest,
        "surfaceVariant": highest,
        "onSurfaceVariant": on_variant,
        "outline": outline,
        "outlineVariant": outline_variant,
        "inverseSurface": inverse,
        "inverseOnSurface": on_inverse,
        "scrim": "#000000",
        "shadow": "#000000",
        "positive": tonal["positive"],
        "negative": error,
        "neutralYellow": tonal["neutralYellow"],
        **m3color.Scheme(SEED, dark=dark, chroma=SEED_CHROMA).shades(),
    }


def scheme_id(dark: bool, generation: str | None = None) -> str:
    generation = generation or GENERATION
    contrast = CONTRAST_SUFFIX[CONTRAST] if generation == "md3" else ""
    return f"{SCHEME_NAME}{COLOUR_SUFFIX}{GENERATION_SUFFIX[generation]}{contrast}{'Dark' if dark else 'Light'}"


def palette(generation: str, dark: bool, contrast: str | None = None) -> dict[str, str]:
    if generation == "md3":
        level = m3color.CONTRAST_LEVELS[contrast or CONTRAST]
        return m3dynamic.kernora_roles(SEED, dark, level, STYLE, SEED_CHROMA)
    return _classic_scheme(generation, dark)


def scheme(dark: bool) -> dict[str, str]:
    return palette(GENERATION, dark)


DARK = scheme(True)
LIGHT = scheme(False)


ACCENT_HUES = {
    "blue": 262.0,
    "teal": 192.0,
    "green": 142.0,
    "amber": 80.0,
    "rose": 12.0,
    "violet": 305.0,
}
ACCENT_CHROMA = 40.0


def _harmonized_hue(hue: float) -> float:
    seed = m3color.Hct.from_hex(SEED).hue
    difference = (seed - hue + 540.0) % 360.0 - 180.0
    rotation = max(-15.0, min(15.0, difference * 0.5))
    return (hue + rotation) % 360.0


def accents(dark: bool) -> list[tuple[str, str, str]]:
    result = []
    for name, hue in ACCENT_HUES.items():
        h = _harmonized_hue(hue)
        container = m3color.hex_from_rgb(m3color.rgb_from_hct(h, ACCENT_CHROMA, 30 if dark else 90))
        content = m3color.hex_from_rgb(m3color.rgb_from_hct(h, ACCENT_CHROMA * 0.5, 90 if dark else 10))
        result.append((name, container, content))
    return result


FULL = -1
CORNERS = {
    "dialog": (2, 4, 28),
    "sheet": (2, 16, 28),
    "card": (2, 8, 24),
    "cardInner": (2, 8, 6),
    "tile": (2, 8, 20),
    "listItem": (0, 4, 20),
    "button": (2, 4, FULL),
    "field": (2, 4, FULL),
    "chip": (FULL, FULL, 8),
    "menu": (2, 4, 16),
    "tooltip": (2, 4, 8),
    "image": (0, 4, 12),
    "indicator": (0, 4, FULL),
    "snackbar": (2, 4, 4),
    "fab": (FULL, FULL, 16),
    "panel": (0, 8, FULL),
    "window": (2, 8, 12),
}


def corner(kind: str, generation: str | None = None) -> int:
    return CORNERS[kind][GENERATIONS.index(generation or GENERATION)]


ELEVATION = {
    "md1": ((0, 0, 0.0), (3, 1, 0.24), (6, 3, 0.23), (20, 10, 0.19), (28, 14, 0.25), (38, 19, 0.30)),
    "md2": ((0, 0, 0.0), (3, 1, 0.20), (5, 2, 0.20), (10, 4, 0.20), (16, 6, 0.22), (24, 9, 0.24)),
    "md3": ((0, 0, 0.0), (2, 1, 0.15), (4, 2, 0.18), (8, 3, 0.20), (16, 5, 0.25), (28, 6, 0.45)),
}

ELEVATION_LEVEL = {
    "card": (1, 1, 0),
    "button": (2, 2, 0),
    "fab": (3, 3, 3),
    "field": (1, 1, 0),
    "menu": (3, 3, 2),
    "dialog": (5, 5, 3),
    "sheet": (4, 4, 5),
    "snackbar": (3, 3, 3),
    "panel": (3, 2, 2),
}

COMPONENT = {
    "md1": {"buttonCase": "upper", "control": "classic", "tile": "icon", "slabGap": 8},
    "md2": {"buttonCase": "upper", "control": "classic", "tile": "circle", "slabGap": 8},
    "md3": {"buttonCase": "none", "control": "m3", "tile": "tile", "slabGap": 2},
}

SHAPE = {
    "none": 0,
    "extraSmall": 4,
    "small": 8,
    "medium": 12,
    "large": 16,
    "largeIncreased": 20,
    "extraLarge": 28,
    "extraLargeIncreased": 32,
    "extraExtraLarge": 48,
    "full": 999,
}


TYPEFACES = {"md1": "Roboto", "md2": "Roboto", "md3": "Google Sans Flex"}
TYPEFACE = TYPEFACES[GENERATION]
TYPEFACE_FALLBACK = "Noto Sans"
SYSTEM_TYPEFACE = "Google Sans"
FONT_SCALES = (0.85, 1.0, 1.15, 1.3, 1.5, 1.8, 2.0)
FONT_SCALE_FROM = (8, 10, 12, 14, 18, 20, 24, 30, 100)
FONT_SCALE_TO = {
    1.15: (9.2, 11.5, 13.8, 16.4, 19.8, 21.8, 25.2, 30, 100),
    1.3: (10.4, 13, 15.6, 18.8, 21.6, 23.6, 26.4, 30, 100),
    1.5: (12, 15, 18, 22, 24, 26, 28, 30, 100),
    1.8: (14.4, 18, 21.6, 24.4, 27.6, 30.8, 32.8, 34.8, 100),
    2.0: (16, 20, 24, 26, 30, 34, 36, 38, 100),
}
SYSTEM_OPTICAL_SIZE = {"brand": 18, "plain": 17}

TYPE_SCALE = {
    "displayLarge": (57, 64, 400, -0.25),
    "displayMedium": (45, 52, 400, 0.0),
    "displaySmall": (36, 44, 400, 0.0),
    "headlineLarge": (32, 40, 400, 0.0),
    "headlineMedium": (28, 36, 400, 0.0),
    "headlineSmall": (24, 32, 400, 0.0),
    "titleLarge": (22, 28, 400, 0.0),
    "titleMedium": (16, 24, 500, 0.15),
    "titleSmall": (14, 20, 500, 0.1),
    "bodyLarge": (16, 24, 400, 0.5),
    "bodyMedium": (14, 20, 400, 0.25),
    "bodySmall": (12, 16, 400, 0.4),
    "labelLarge": (14, 20, 500, 0.1),
    "labelMedium": (12, 16, 500, 0.5),
    "labelSmall": (11, 16, 500, 0.5),
}

TYPE_OVERRIDES = {
    "displayLarge": {"md1": (57, 64, 300, 0.0), "md2": (57, 64, 300, 0.0)},
    "displayMedium": {"md1": (45, 52, 300, 0.0), "md2": (45, 52, 300, 0.0)},
    "displaySmall": {"md1": (36, 44, 300, 0.0), "md2": (36, 44, 300, 0.0)},
    "titleLarge": {"md1": (20, 28, 500, 0.0), "md2": (20, 28, 500, 0.15)},
}

GOOGLE_SANS_TRACKING = {
    "displayLarge": 0.0,
    "titleMedium": 0.0,
    "titleSmall": 0.0,
    "bodyLarge": 0.0,
    "bodyMedium": 0.0,
    "bodySmall": 0.1,
    "labelLarge": 0.0,
    "labelMedium": 0.1,
    "labelSmall": 0.1,
}

GOOGLE_SANS_EMPHASIZED_TRACKING = {
    "bodySmall": 0.0,
}

CLASSIC_BUTTON_TRACKING = 1.25


def type_style(style: str, generation: str | None = None) -> tuple[float, float, int, float]:
    generation = generation or GENERATION
    size, line, weight, tracking = TYPE_OVERRIDES.get(style, {}).get(generation, TYPE_SCALE[style])
    if TYPEFACES[generation] == "Google Sans Flex":
        tracking = GOOGLE_SANS_TRACKING.get(style, tracking)
    return size, line, weight, tracking


def emphasized_type_style(style: str, generation: str | None = None) -> tuple[float, float, int, float]:
    generation = generation or GENERATION
    size, line, weight, tracking = type_style(style, generation)
    if TYPEFACES[generation] == "Google Sans Flex":
        weight = min(1000, weight + 100)
        tracking = GOOGLE_SANS_EMPHASIZED_TRACKING.get(style, tracking)
    elif generation == "md3":
        weight = 500 if weight < 500 else 700
    return size, line, weight, tracking


KDE_FONT_POINT_SIZE = 10.5
KDE_SMALL_FONT_POINT_SIZE = 9.0


MOTION_DURATION = {
    "short1": 50,
    "short2": 100,
    "short3": 150,
    "short4": 200,
    "medium1": 250,
    "medium2": 300,
    "medium3": 350,
    "medium4": 400,
    "long1": 450,
    "long2": 500,
    "long3": 550,
    "long4": 600,
    "extraLong1": 700,
    "extraLong2": 800,
    "extraLong3": 900,
    "extraLong4": 1000,
}

MOTION_EASING = {
    "standard": (0.2, 0.0, 0.0, 1.0),
    "standardAccelerate": (0.3, 0.0, 1.0, 1.0),
    "standardDecelerate": (0.0, 0.0, 0.0, 1.0),
    "emphasized": (0.05, 0.0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1.0),
    "emphasizedAccelerate": (0.3, 0.0, 0.8, 0.15),
    "emphasizedDecelerate": (0.05, 0.7, 0.1, 1.0),
    "legacy": (0.4, 0.0, 0.2, 1.0),
}

CLASSIC_EASING = {
    "standard": (0.4, 0.0, 0.2, 1.0),
    "standardAccelerate": (0.4, 0.0, 1.0, 1.0),
    "standardDecelerate": (0.0, 0.0, 0.2, 1.0),
    "emphasized": (0.4, 0.0, 0.2, 1.0),
    "emphasizedAccelerate": (0.4, 0.0, 1.0, 1.0),
    "emphasizedDecelerate": (0.0, 0.0, 0.2, 1.0),
    "legacy": (0.4, 0.0, 0.2, 1.0),
}

SPRING = {
    "spatialFast": (0.9, 0.1679),
    "spatialDefault": (0.9, 0.2375),
    "spatialSlow": (0.9, 0.3628),
    "effectsFast": (1.0, 0.1019),
    "effectsDefault": (1.0, 0.1571),
    "effectsSlow": (1.0, 0.2221),
    "expressiveFast": (0.6, 0.2221),
    "expressiveDefault": (0.8, 0.3223),
    "expressiveSlow": (0.8, 0.4443),
}


STATE = {
    "hover": 0.08,
    "focus": 0.10,
    "pressed": 0.10,
    "dragged": 0.16,
    "disabledContent": 0.38,
    "disabledContainer": 0.12,
}


SPACING = {
    "xs": 4,
    "s": 8,
    "m": 12,
    "l": 16,
    "xl": 24,
    "xxl": 32,
}


def rgb(role: str, dark: bool = True) -> tuple[int, int, int]:
    table = DARK if dark else LIGHT
    return m3color.rgb_from_hex(table[role])


def kde_rgb(role: str, dark: bool = True) -> str:
    r, g, b = rgb(role, dark)
    return f"{r},{g},{b}"


def mix(first: str, second: str, amount: float, dark: bool = True) -> str:
    a = rgb(first, dark)
    b = rgb(second, dark)
    return m3color.hex_from_rgb(
        tuple(round(a[i] + (b[i] - a[i]) * amount) for i in range(3))
    )
