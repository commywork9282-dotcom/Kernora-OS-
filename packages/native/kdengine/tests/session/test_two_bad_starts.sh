#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

: > "$state/enabled"
printf '2\n' > "$state/attempts"
"$session_dir/kdp-session" || fail "kdp-session failed"
grep -Fxq plasma "$events" || fail "plasma did not start"
if grep -Fxq engine "$events"; then
  fail "engine started with two failed attempts"
fi
if [ -e "$state/enabled" ]; then
  fail "enabled was not removed"
fi
[ -f "$state/last-rescue" ] || fail "last-rescue missing"
line=$(cat "$state/last-rescue")
case "$line" in
  *" crash") ;;
  *) fail "bad last-rescue: $line" ;;
esac
if ! printf '%s\n' "$line" | grep -Eq '^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z crash$'; then
  fail "bad last-rescue format: $line"
fi
if [ "$(printf '%s\n' "$line" | wc -l)" -ne 1 ]; then
  fail "last-rescue is not one line"
fi
exit 0
