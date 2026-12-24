#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
package_root="$project_root/packages/native/kengine"
# shellcheck disable=SC1091
source "$project_root/configs/upstream/base.env"
package_version=$(dpkg-parsechangelog -l"$package_root/debian/changelog" -S Version)
deb=${1:-$project_root/_build/binary-packages/kengine_${package_version}_${BASE_ARCH}.deb}

fail() {
  printf 'kengine binary test: %s\n' "$*" >&2
  exit 1
}

[[ -s "$deb" ]] || fail "binary package does not exist"
[[ "$(dpkg-deb --field "$deb" Package)" == "kengine" ]] || fail "wrong package name"
[[ "$(dpkg-deb --field "$deb" Version)" == "$package_version" ]] || fail "wrong package version"
depends=$(dpkg-deb --field "$deb" Depends)
for package in kwin-decoration-kernora pkexec plasma-workspace polkitd qt6-wayland xkb-data; do
  [[ ", $depends," == *", $package"[,\ ]* ]] || fail "does not depend on $package"
done
[[ "$depends" == *"qt6-base-private-abi (= "* ]] || fail "is not tied to the Qt it was built with"

temporary_root=$(mktemp -d /tmp/kengine-test.XXXXXX)
trap 'find "$temporary_root" -depth -delete' EXIT
dpkg-deb --extract "$deb" "$temporary_root/root"
dpkg-deb --control "$deb" "$temporary_root/control"
root="$temporary_root/root"
for program in kengine kdp-announce kdp-bridge kdp-collect-logs kdp-cursors kdp-desk kdp-lock kdp-mode kdp-start kdp-supervise kernora-rescue; do
  [[ -x "$root/usr/libexec/kernora/$program" ]] || fail "$program is missing"
done
[[ -x "$root/usr/bin/kdp-session" ]] || fail "kdp-session is missing"
[[ -z "$(find "$root" -perm /7000 -print -quit)" ]] || fail "a file has special rights"
[[ -z "$(find "$root" \( -path '*/etc/*' -o -path '*/var/*' \) -print -quit)" ]] || fail "the package brings settings or state; the mode must stay off after installing"
[[ -s "$root/usr/share/polkit-1/actions/org.kernora.kdp.policy" ]] || fail "polkit actions are missing"
grep -Fxq 'TryExec=/var/lib/kernora/kdp/enabled' "$root/usr/share/wayland-sessions/kernora-kdp.desktop" \
  || fail "the login screen shows the session while the mode is off"
[[ -s "$root/usr/lib/systemd/system/kernora-rescue.service" ]] || fail "the rescue service is missing"
if readelf --dynamic "$root/usr/libexec/kernora/kernora-rescue" | grep -F NEEDED | grep -Fvq 'libc.so.6'; then
  fail "the rescue program needs more than libc"
fi
for program in kengine kdp-bridge kdp-supervise; do
  ! readelf --dynamic "$root/usr/libexec/kernora/$program" | grep -F NEEDED | grep -Eq 'Qt6|KF6' \
    || fail "$program is linked to Qt or KDE Frameworks"
done
! grep -Eq 'systemctl.*(enable|start)|deb-systemd-invoke.*start' "$temporary_root/control/postinst" \
  || fail "installing the package starts something"
grep -Fq '/usr/libexec/kernora/kdp-mode off' "$temporary_root/control/prerm" \
  || fail "removing the package leaves the experimental mode on"
grep -Fq '[ -d /var/lib/kernora/kdp ]' "$temporary_root/control/prerm" \
  && ! grep -Fq 'kdp/enabled' "$temporary_root/control/prerm" \
  || fail "removing the package after a rescue leaves the login screen on a session that is gone"
grep -Fq 'systemctl stop kernora-rescue.service' "$temporary_root/control/prerm" \
  || fail "removing the package leaves the rescue program running"
[[ -s "$root/usr/share/icons/hicolor/scalable/apps/kdp.svg" ]] || fail "the icon is missing"
[[ -s "$root/usr/share/doc/kengine/copyright" ]] || fail "copyright is missing"

printf 'kengine binary test: OK\n'
