#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

for bad in "abc" "" "9999999999" "999999999999999999999999999999999" "-3" "2x" "12 34"; do
  : > "$state/enabled"
  printf '%s' "$bad" > "$state/attempts"
  rm -f "$state/last-rescue"
  : > "$events"
  "$session_dir/kdp-session" || fail "kdp-session failed for attempts '$bad'"
  grep -Fxq plasma "$events" || fail "plasma did not start for attempts '$bad'"
  if grep -Fxq engine "$events"; then
    fail "engine started for attempts '$bad'"
  fi
  [ -e "$state/enabled" ] && fail "enabled kept for attempts '$bad'"
  [ -f "$state/last-rescue" ] || fail "last-rescue missing for attempts '$bad'"
done

rm -f "$state/enabled"
printf 'junk\n' > "$state/attempts"
"$session_dir/kdp-mode" attempt || fail "attempt failed on broken attempts"
[ "$(cat "$state/attempts")" = 3 ] || fail "broken attempts not treated as 2"

printf '999999999999999999999999999999\n' > "$state/attempts"
"$session_dir/kdp-mode" attempt || fail "attempt failed on huge attempts"
[ "$(cat "$state/attempts")" = 3 ] || fail "huge attempts not treated as 2"
exit 0
