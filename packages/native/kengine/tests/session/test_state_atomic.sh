#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

: > "$state/enabled"
printf '0\n' > "$state/attempts"
inode1=$(stat -c %i "$state/attempts")
"$session_dir/kdp-mode" attempt || fail "attempt failed"
[ "$(cat "$state/attempts")" = 1 ] || fail "attempt not written"
inode2=$(stat -c %i "$state/attempts")
[ "$inode1" != "$inode2" ] || fail "attempts file rewritten in place"

: > "$events"
"$session_dir/kdp-mode" off crash || fail "off failed"
line1=$(cat "$state/last-rescue")
inode3=$(stat -c %i "$state/last-rescue")
"$session_dir/kdp-mode" off crash || fail "second off failed"
inode4=$(stat -c %i "$state/last-rescue")
[ "$inode3" != "$inode4" ] || fail "last-rescue rewritten in place"
[ "$(cat "$state/last-rescue")" = "$line1" ] || fail "last-rescue changed"

for f in "$state"/.tmp.*; do
  [ -e "$f" ] && fail "temporary file left: $f"
done

printf '0\n' > "$state/attempts"
(
  i=0
  while [ "$i" -lt 150 ]; do
    "$session_dir/kdp-mode" attempt || exit 1
    i=$((i + 1))
  done
) &
writer=$!
bad=0
while kill -0 "$writer" 2>/dev/null; do
  value=$(cat "$state/attempts" 2>/dev/null)
  case "$value" in
    ''|*[!0-9]*) bad=1 ;;
  esac
done
wait "$writer" || fail "writer failed"
[ "$bad" = 0 ] || fail "reader saw a partial attempts file"
[ "$(cat "$state/attempts")" = 150 ] || fail "final attempts wrong"
exit 0
