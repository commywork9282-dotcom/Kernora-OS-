#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

for bad in bogus KEYS ""; do
  if "$session_dir/kdp-collect-logs" "$bad" 2>/dev/null; then
    fail "collect-logs accepted reason '$bad'"
  fi
done
if "$session_dir/kdp-collect-logs" 2>/dev/null; then
  fail "collect-logs accepted a missing reason"
fi
count=$(ls -1 "$logdir" | wc -l)
[ "$count" = 0 ] || fail "collect-logs made directories for bad reasons"

: > "$state/enabled"
rm -f "$state/last-rescue"
if "$session_dir/kdp-mode" off bogus 2>/dev/null; then
  fail "kdp-mode off accepted a bad reason"
fi
[ -e "$state/enabled" ] || fail "enabled changed on a bad reason"
[ -e "$state/last-rescue" ] && fail "last-rescue written on a bad reason"

for good in keys crash settings; do
  : > "$state/enabled"
  "$session_dir/kdp-mode" off "$good" || fail "kdp-mode off refused '$good'"
  grep -q " $good\$" "$state/last-rescue" || fail "last-rescue reason wrong for '$good'"
  "$session_dir/kdp-collect-logs" "$good" || fail "collect-logs refused '$good'"
done
exit 0
