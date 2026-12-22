#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

: > "$state/enabled"
printf '0\n' > "$state/attempts"
KDP_FAKE_ENGINE=crash /usr/bin/timeout 10 "$session_dir/kdp-session" || fail "kdp-session failed"
first=$(sed -n '1p' "$events")
second=$(sed -n '2p' "$events")
[ "$first" = engine ] || fail "engine did not start first: $first"
[ "$second" = plasma ] || fail "plasma did not start after crash: $second"
[ "$(cat "$state/attempts")" = 1 ] || fail "attempt not counted"
[ -e "$state/enabled" ] || fail "enabled removed on a single crash"
exit 0
