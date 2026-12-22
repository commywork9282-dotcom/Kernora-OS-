#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

rm -f "$state/enabled"
"$session_dir/kdp-session" || fail "kdp-session failed"
grep -Fxq plasma "$events" || fail "plasma did not start"
if grep -Fxq engine "$events"; then
  fail "engine started while mode is off"
fi
exit 0
