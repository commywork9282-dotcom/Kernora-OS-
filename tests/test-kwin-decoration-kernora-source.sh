#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
package_root="$project_root/packages/native/kwin-decoration-kernora"
source="$package_root/src/decoration.cpp"

fail() {
  printf 'kwin-decoration-kernora source test: %s\n' "$*" >&2
  exit 1
}

for dependency in dpkg-parsechangelog grep python3; do
  command -v "$dependency" >/dev/null 2>&1 \
    || fail "required command not found: $dependency"
done

[[ "$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Version)" == "1.0.1" ]] \
  || fail "unexpected source version"
[[ "$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Distribution)" == "UNRELEASED" ]] \
  || fail "development package must remain UNRELEASED"
[[ "$(<"$package_root/debian/source/format")" == "3.0 (native)" ]] || fail "wrong source format"
[[ -x "$package_root/debian/rules" ]] || fail "debian/rules is not executable"

control="$package_root/debian/control"
grep -Fxq 'Package: kwin-decoration-kernora' "$control" || fail "binary stanza is missing"
grep -Fxq ' libkdecorations3-dev (>= 4:6.3),' "$control" || fail "KDecoration3 headers are not a build dependency"
grep -Fq 'dh $@ --buildsystem=cmake' "$package_root/debian/rules" || fail "not built with CMake"
grep -Fq 'kcoreaddons_add_plugin(org.kernora.decoration' "$package_root/CMakeLists.txt" \
  && grep -Fq 'INSTALL_NAMESPACE "${KDECORATION_PLUGIN_DIR}"' "$package_root/CMakeLists.txt" \
  || fail "decoration is not installed as a KDecoration3 plugin"

grep -Fq 'constexpr qreal HeaderHeight = 48;' "$source" \
  && grep -Fq 'constexpr qreal ChipStart = 12;' "$source" \
  && grep -Fq 'constexpr qreal NameMaxWidth = 130;' "$source" \
  && grep -Fq 'constexpr qreal ButtonWidth = 48;' "$source" \
  && grep -Fq 'constexpr qreal ButtonMarginEnd = 8;' "$source" \
  && grep -Fq 'constexpr int HoverAlpha = 28;' "$source" \
  && grep -Fq 'constexpr int PressedAlpha = 38;' "$source" \
  && grep -Fq 'constexpr int LightUnfocusedAlpha = 166;' "$source" \
  && grep -Fq 'constexpr int DarkUnfocusedAlpha = 140;' "$source" \
  && grep -Fq 'constexpr int LayoutMenuDelayMs = 350;' "$source" \
  || fail "the header does not use the Android 17 app header sizes and colours"
grep -Fxq 'Files: src/decoration.cpp' "$package_root/debian/copyright" \
  && grep -Fq 'SPDX-FileCopyrightText: 2024 The Android Open Source Project' "$source" \
  || fail "the AOSP header icons are not credited"

python3 -I - "$package_root/src/metadata.json" <<'PY' || fail "decoration metadata is wrong"
import json, sys
meta = json.load(open(sys.argv[1], encoding="utf-8"))
assert meta["KPlugin"]["Id"] == "org.kernora.decoration"
assert "org.kde.kdecoration3" in meta["KPlugin"]["ServiceTypes"]
assert meta["org.kde.kdecoration3"]["recommendedBorderSize"] == "None"
PY

printf 'kwin-decoration-kernora source test: OK\n'
