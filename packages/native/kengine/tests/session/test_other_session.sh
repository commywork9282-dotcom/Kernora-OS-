#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

mkdir -p "$(dirname "$unit")"
for id in 6 ''; do
  : > "$events"
  echo 5 > "$mark"
  XDG_SESSION_ID=$id "$session_dir/kdp-start" || fail "kdp-start failed"
  happened 'kwin --xwayland'
done
: > "$events"
rm "$mark"
"$session_dir/kdp-start" || fail "kdp-start failed without a mark"
happened 'kwin --xwayland'
: > "$events"
echo 5 > "$mark"
"$session_dir/kdp-start" || fail "kdp-start failed in its own session"
happened engine
exit 0
