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

[[ "$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Version)" == "1.0.1" ]] \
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
grep -Fq 'INSTALL_NAMESPACE "kwin/effects/plugins"' "$package_root/CMakeLists.txt" || fail "effect is not installed as a KWin plugin"

python3 -I - "$package_root/src/metadata.json" <<'PY' || fail "effect metadata is wrong"
import json, sys
meta = json.load(open(sys.argv[1], encoding="utf-8"))
assert meta["KPlugin"]["EnabledByDefault"] is True
assert meta["org.kde.kwin.effect"]["exclusiveGroup"] == "toplevel-open-close-animation"
PY

python3 -I - "$kwinrc" <<'PY' || fail "kwinrc does not hand open, close and minimise to the launch effect"
import configparser, sys
config = configparser.ConfigParser(interpolation=None, strict=False)
config.optionxform = str
config.read(sys.argv[1])
plugins = config["Plugins"]
expected = {"kernoralaunchEnabled": "true", "scaleEnabled": "false", "squashEnabled": "false"}
for key, value in expected.items():
    if plugins.get(key) != value:
        raise SystemExit(key)
PY

printf 'kwin-effect-kernora-launch source test: OK\n'
