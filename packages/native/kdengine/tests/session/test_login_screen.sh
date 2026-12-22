#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

login="$KDP_TEST_ROOT/var/lib/sddm"
override="$KDP_TEST_ROOT/etc/sddm.conf.d/60-kernora-kdp.conf"

"$session_dir/kdp-mode" on || fail "on failed without a login screen"
"$session_dir/kdp-mode" off || fail "off failed without a login screen"
[ ! -e "$login" ] || fail "a folder of the login screen was made up"

mkdir -p "$login"
cat > "$login/state.conf" <<'EOS'
[Last]
# Name of the last logged-in user.
User=somebody

# Name of the session
Session=/usr/share/wayland-sessions/plasma.desktop
EOS
"$session_dir/kdp-mode" on || fail "on failed"
[ -x "$state/enabled" ] || fail "the login screen would not show the session"
[ "$(sed -n 2p "$login/state.conf")" = 'Session=/usr/share/wayland-sessions/kernora-kdp.desktop' ] || fail "the session is not chosen"
[ "$(grep -c '^Session=' "$login/state.conf")" = 1 ] || fail "two sessions are chosen"
grep -Fxq 'User=somebody' "$login/state.conf" || fail "the user is forgotten"
grep -Fxq 'Session=kernora-kdp' "$override" || fail "the automatic login keeps the old session"

"$session_dir/kdp-mode" off keys || fail "off failed"
grep -Fxq 'Session=/usr/share/wayland-sessions/plasma.desktop' "$login/state.conf" || fail "Plasma is not chosen again"
[ "$(grep -c '^Session=' "$login/state.conf")" = 1 ] || fail "two sessions are chosen after off"
[ ! -e "$override" ] || fail "the automatic login is still changed"

rm "$login/state.conf"
"$session_dir/kdp-mode" on || fail "on failed without the state of the login screen"
[ "$(cat "$login/state.conf")" = '[Last]
Session=/usr/share/wayland-sessions/kernora-kdp.desktop' ] || fail "the new state is wrong"
exit 0
