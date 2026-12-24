#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

login="$KDP_TEST_ROOT/var/lib/sddm"
override="$KDP_TEST_ROOT/etc/sddm.conf.d/zz-kernora-kdp.conf"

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

sed -i 's|^Session=.*|Session=/usr/share/wayland-sessions/other.desktop|' "$login/state.conf"
"$session_dir/kdp-mode" off || fail "off failed while the mode is off"
grep -Fxq 'Session=/usr/share/wayland-sessions/other.desktop' "$login/state.conf" || fail "a session chosen since is thrown away"

rm "$login/state.conf"
"$session_dir/kdp-mode" on || fail "on failed without the state of the login screen"
[ "$(cat "$login/state.conf")" = '[Last]
Session=/usr/share/wayland-sessions/kernora-kdp.desktop' ] || fail "the new state is wrong"

main="$KDP_TEST_ROOT/etc/sddm.conf"
settings='[Theme]
Current=kernora
Session=not-this

[Autologin]
User=somebody
Session = plasmax11
Relogin=false

[Users]
Session=nor-this'
printf '%s\n\n' "$settings" > "$main"
chmod 600 "$main"
cp "$main" "$work/before"
for round in 1 2; do
  rm -f "$state/enabled"
  "$session_dir/kdp-mode" on || fail "on failed with an automatic login"
done
[ "$(grep Session "$main")" = 'Session=not-this
Session=kernora-kdp
Session=nor-this' ] || fail "the automatic login is wrong: $(cat "$main")"
[ "$(stat -c %a "$main")" = 600 ] || fail "others can read the settings of the login screen"
"$session_dir/kdp-mode" off keys || fail "off failed with an automatic login"
sed 's/^Session = /Session=/' "$work/before" | cmp - "$main" || fail "the old settings are not back"
[ ! -e "$state/login-session" ] || fail "the old session is still kept"

"$session_dir/kdp-mode" on || fail "on failed"
rm "$state/enabled"
"$session_dir/kdp-mode" off || fail "off failed after the keys had turned the mode off"
sed 's/^Session = /Session=/' "$work/before" | cmp - "$main" || fail "the old settings are not back after the keys"
[ ! -e "$override" ] || fail "the automatic login is still changed after the keys"

"$session_dir/kdp-mode" on || fail "on failed"
rm "$state/login-session"
"$session_dir/kdp-mode" off || fail "off failed without the old session"
grep -Fxq 'Session=plasma' "$main" || fail "the automatic login would start the engine again"

"$session_dir/kdp-mode" on || fail "on failed"
sed -i 's/^Session=kernora-kdp/Session=other/' "$main"
"$session_dir/kdp-mode" off || fail "off failed"
grep -Fxq 'Session=other' "$main" || fail "a newer choice was thrown away"
exit 0
