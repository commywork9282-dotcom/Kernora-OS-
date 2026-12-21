#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
package_root="$project_root/packages/native/kwin-effect-kernora-launch"
kwinrc="$project_root/packages/native/kernora-desktop/data/xdg-kwinrc/kwinrc"

fail() {
  printf 'kwin-effect-kernora-launch source test: %s\n' "$*" >&2
  exit 1
}

for dependency in dpkg-parsechangelog grep python3; do
  command -v "$dependency" >/dev/null 2>&1 \
    || fail "required command not found: $dependency"
done

[[ "$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Version)" == "1.0.4" ]] \
  || fail "unexpected source version"
[[ "$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Distribution)" == "UNRELEASED" ]] \
  || fail "development package must remain UNRELEASED"
[[ "$(<"$package_root/debian/source/format")" == "3.0 (native)" ]] || fail "wrong source format"
[[ -x "$package_root/debian/rules" ]] || fail "debian/rules is not executable"

control="$package_root/debian/control"
grep -Fxq 'Package: kwin-effect-kernora-launch' "$control" || fail "binary stanza is missing"
grep -Fxq ' kwin-dev (>= 4:6.3.6),' "$control" || fail "KWin headers are not a build dependency"
grep -Fq 'dh $@ --buildsystem=cmake' "$package_root/debian/rules" || fail "not built with CMake"
grep -Fq 'kcoreaddons_add_plugin(kernoralaunch' "$package_root/CMakeLists.txt" || fail "effect target is missing"
grep -Fq 'kcoreaddons_add_plugin(kernoracharging' "$package_root/CMakeLists.txt" || fail "charging ripple target is missing"
grep -Fq 'static constexpr qreal kDuration = 1750;' "$package_root/src/charging/charging.cpp" \
  && grep -Fq 'SPDX-License-Identifier: Apache-2.0' "$package_root/src/charging/rippleshader.h" \
  && grep -Fxq 'Files: src/charging/rippleshader.h' "$package_root/debian/copyright" \
  || fail "the charging ripple is not the AOSP one or is not credited"
grep -Fq 'kcoreaddons_add_plugin(kernorablur' "$package_root/CMakeLists.txt" \
  && grep -Fxq ' libkdecorations3-dev (>= 4:6.3),' "$control" \
  && grep -Fq 'static constexpr qreal kHomeDepth = 0.05;' "$package_root/src/blur/blur.cpp" \
  && grep -Fq 'static constexpr qreal kAppDepth = 0.025;' "$package_root/src/blur/blur.cpp" \
  && grep -Fq 'static constexpr double kRadiusToSigma = 0.57735;' "$package_root/src/blur/kawase.h" \
  && grep -Fxq 'Files: src/blur/kawase.h' "$package_root/debian/copyright" \
  || fail "the blur is not the one of Android 17 or is not credited"
grep -Fq 'static constexpr int kGrace = 100;' "$package_root/src/blur/blur.cpp" \
  && grep -Fq 'pane.grace->start(kGrace);' "$package_root/src/blur/blur.cpp" \
  || fail "the blur drops out for a frame when a window replaces its blur region while a commit is pending"
grep -Fq 'INSTALL_NAMESPACE "kwin/effects/plugins"' "$package_root/CMakeLists.txt" || fail "effect is not installed as a KWin plugin"
grep -Fq 'w->windowClass().startsWith(QLatin1String("ksplashqml "))' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kSplashOutDuration = 150;' "$package_root/src/launch.cpp" \
  || fail "the splash after login does not fade out like the Pixel lock wallpaper"
grep -Fq 'static constexpr char kCoverDirectory[] = "/var/lib/kernora/greeter-cover";' "$package_root/src/launch.cpp" \
  && grep -Fq 'info.st_uid != owner || (info.st_mode & S_IWOTH)' "$package_root/src/launch.cpp" \
  && grep -Fq 'O_RDONLY | O_NOFOLLOW | O_CLOEXEC' "$package_root/src/launch.cpp" \
  && grep -Fq 'drawCover(renderTarget, viewport, screen);' "$package_root/src/launch.cpp" \
  && grep -Fq 'return !m_covers.empty();' "$package_root/src/launch.cpp" \
  || fail "the session does not start from the login screen's last frame"

grep -Fq 'static constexpr qreal kResizeDuration = 300;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kVeilIcon = 96;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kVeilIconFade = 50;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kVeilExitDelay = 33;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kVeilExitDuration = 200;' "$package_root/src/launch.cpp" \
  && grep -Fq 'connect(w, &KWin::EffectWindow::windowFrameGeometryChanged, this, &LaunchEffect::reshaped);' "$package_root/src/launch.cpp" \
  && grep -Fq 'QStringLiteral("Colors:Header")' "$package_root/src/launch.cpp" \
  && grep -Fq 'if (w->window()->isInteractiveMove() || w->window()->isInteractiveResize() || before.fullScreen != after.fullScreen) {' "$package_root/src/launch.cpp" \
  || fail "maximize and snap do not move under the Android 17 resize veil"

[ "$(grep -c 'if (w->isOutline()) {' "$package_root/src/launch.cpp")" = 2 ] \
  || fail "the snap zone highlight gets a second fade from fading popups"

grep -Fq 'static constexpr qreal kPopupDuration = 250;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kEpicenter = 48;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kTooltipDuration = 150;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kDialogInDuration = 220;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kDialogOutDuration = 150;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kDimAmount = 0.6;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kNoteDuration = 400;' "$package_root/src/launch.cpp" \
  && grep -Fq 'return surface && surface->slideOnShowHide();' "$package_root/src/launch.cpp" \
  && grep -Fq 'data.multiplyBrightness(std::pow(1 - kDimAmount * dim->value, 2.2));' "$package_root/src/launch.cpp" \
  && grep -Fq 'w->setData(KWin::WindowForceBlurRole, value);' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kTooltipTallest = 72;' "$package_root/src/launch.cpp" \
  && grep -Fq 'static constexpr qreal kBackdropIn = 220;' "$package_root/src/launch.cpp" \
  && grep -Fq 'w->windowClass() == QLatin1String("ksmserver-logout-greeter ksmserver-logout-greeter")' "$package_root/src/launch.cpp" \
  && grep -Fq '&KWin::EffectsHandler::showingDesktopChanged, this, &LaunchEffect::showingDesktopChanged' "$package_root/src/launch.cpp" \
  || fail "menus, tooltips, dialogs, notifications and show desktop do not move like on Android 17"

python3 -I - "$package_root/src/metadata.json" <<'PY' || fail "effect metadata is wrong"
import json, sys
meta = json.load(open(sys.argv[1], encoding="utf-8"))
assert meta["KPlugin"]["EnabledByDefault"] is True
assert meta["org.kde.kwin.effect"]["exclusiveGroup"] == "toplevel-open-close-animation"
PY
python3 -I - "$package_root/src/charging/metadata.json" <<'PY' || fail "charging ripple metadata is wrong"
import json, sys
meta = json.load(open(sys.argv[1], encoding="utf-8"))
assert meta["KPlugin"]["EnabledByDefault"] is True
PY

python3 -I - "$package_root/src/blur/metadata.json" <<'PY' || fail "blur metadata is wrong"
import json, sys
meta = json.load(open(sys.argv[1], encoding="utf-8"))
assert meta["KPlugin"]["EnabledByDefault"] is True
PY

python3 -I - "$kwinrc" <<'PY' || fail "kwinrc does not hand open, close and minimise to the launch effect"
import configparser, sys
config = configparser.ConfigParser(interpolation=None, strict=False)
config.optionxform = str
config.read(sys.argv[1])
plugins = config["Plugins"]
expected = {"kernoralaunchEnabled": "true", "blurEnabled": "false", "loginEnabled": "false", "maximizeEnabled": "false", "scaleEnabled": "false", "squashEnabled": "false", "fadingpopupsEnabled": "false", "slidingpopupsEnabled": "false", "morphingpopupsEnabled": "false", "dialogparentEnabled": "false", "dimscreenEnabled": "false", "windowapertureEnabled": "false", "fullscreenEnabled": "false"}
for key, value in expected.items():
    if plugins.get(key) != value:
        raise SystemExit(key)
PY

printf 'kwin-effect-kernora-launch source test: OK\n'
