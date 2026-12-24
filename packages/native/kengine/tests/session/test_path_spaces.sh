#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

export KDP_TEST_ROOT="$work/root with spaces"
state="$KDP_TEST_ROOT/var/lib/kernora/kdp"
logdir="$KDP_TEST_ROOT/var/log/kernora/kdp"
export XDG_RUNTIME_DIR="$work/run with spaces"
unit="$XDG_RUNTIME_DIR/systemd/user/plasma-kwin_wayland.service.d/kdp.conf"
mark="$XDG_RUNTIME_DIR/kdp-session"
mkdir -p "$state" "$logdir" "$KDP_TEST_ROOT/var/log/kernora" "$XDG_RUNTIME_DIR"

rm -f "$state/enabled"
: > "$events"
"$session_dir/kdp-session" || fail "session failed with spaces"
grep -Fxq plasma "$events" || fail "plasma did not start with spaces"

: > "$state/enabled"
printf '0\n' > "$state/attempts"
: > "$events"
KDP_FAKE_ENGINE=crash "$session_dir/kdp-session" || fail "session failed with spaces on crash"
happened 'plasma\nengine\nsettled\nplasma\nkwin --xwayland'
clean
[ "$(cat "$state/attempts")" = 1 ] || fail "attempt not counted with spaces"

"$session_dir/kdp-collect-logs" keys || fail "collect failed with spaces"
dir=$(ls -1 "$logdir" | grep -e "-keys$")
[ -e "$logdir/$dir/packages" ] || fail "collect output missing with spaces"

"$session_dir/kdp-mode" off crash || fail "off failed with spaces"
[ -e "$state/enabled" ] && fail "enabled not removed with spaces"
[ -f "$state/last-rescue" ] || fail "last-rescue missing with spaces"
exit 0
