#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

rm -f "$state/enabled"
if KDP_FAKE_SYSTEMCTL=inactive "$session_dir/kdp-mode" on 2>/dev/null; then
  fail "on accepted an inactive rescue service"
fi
[ -e "$state/enabled" ] && fail "enabled written with inactive service"

if KDP_FAKE_SYSTEMCTL=fail "$session_dir/kdp-mode" on 2>/dev/null; then
  fail "on accepted a failed service start"
fi
[ -e "$state/enabled" ] && fail "enabled written with failed start"

printf '2\n' > "$state/attempts"
"$session_dir/kdp-mode" on || fail "on failed with a healthy service"
[ "$(cat "$state/attempts")" = 0 ] || fail "old bad starts are still counted"
[ -e "$state/enabled" ] || fail "enabled missing after on"
[ -f "$KDP_TEST_RESCUE_ACTIVE" ] || fail "rescue service not started"
exit 0
