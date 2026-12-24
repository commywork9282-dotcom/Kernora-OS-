#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
package_root="$project_root/packages/native/kengine"

fail() {
  printf 'kengine source test: %s\n' "$*" >&2
  exit 1
}

for dependency in dpkg-parsechangelog find grep python3; do
  command -v "$dependency" >/dev/null 2>&1 \
    || fail "required command not found: $dependency"
done

version=$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Version)
[[ "$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Distribution)" == "UNRELEASED" ]] \
  || fail "development package must remain UNRELEASED"
[[ "$(<"$package_root/debian/source/format")" == "3.0 (native)" ]] || fail "wrong source format"
[[ -x "$package_root/debian/rules" ]] || fail "debian/rules is not executable"
grep -Fxq "project(kengine VERSION $version LANGUAGES C CXX)" "$package_root/CMakeLists.txt" \
  || fail "CMake and the changelog name different versions"
grep -Fxq 'Package: kengine' "$package_root/debian/control" || fail "binary stanza is missing"
grep -Fq -- '--no-enable --no-start' "$package_root/debian/rules" || fail "the rescue service would start when the package is installed"

unnamed=$(find "$package_root"/{src,tests,tools,session,protocol} -type f \( -name '*.cpp' -o -name '*.h' -o -name '*.c' -o -name '*.py' -o -name '*.kdl' -o -name CMakeLists.txt \) \
  -exec grep -L 'SPDX-License-Identifier' {} +)
[[ -z "$unnamed" ]] || fail "files without a licence: $unnamed"
while IFS= read -r file; do
  grep -Fxq "Files: ${file#"$package_root/"}" "$package_root/debian/copyright" \
    || fail "$file comes from elsewhere and is not credited"
done < <(grep -rlE 'SPDX-License-Identifier: (Apache|LGPL|MIT|BSD|GPL-2)|<copyright>' "$package_root"/{src,protocol,data,session})
! grep -rEq '#include <(Q[A-Z]|K[A-Z][a-z])' "$package_root"/src/{wire,client,engine,bridge,rescue} \
  || fail "the engine, the bridge or the rescue program uses Qt"
! grep -rFq 'kernora.org' "$package_root/src" || fail "a program names a site"

for script in kdp-session kdp-mode kdp-collect-logs kdp-start; do
  sh -n "$package_root/session/$script" || fail "$script has a syntax error"
done
python3 - "$package_root/session/org.kernora.kdp.policy" <<'PYTHON' || fail "polkit actions are wrong"
import sys
import xml.etree.ElementTree as tree

wanted = {}
for action in tree.parse(sys.argv[1]).getroot().iter("action"):
    wanted[action.get("id")] = action.findtext("defaults/allow_active")
assert wanted.get("org.kernora.kdp.mode.on", "").startswith("auth_admin"), wanted
assert all(action.startswith("org.kernora.kdp.") for action in wanted), wanted
PYTHON

settings="$project_root/packages/native/kernora-apps/apps/settings/qml/pages/SystemPage.qml"
grep -Fq '/usr/libexec/kernora/kdp-mode' "$settings" || fail "Settings cannot turn the experimental mode on"

printf 'kengine source test: OK\n'
