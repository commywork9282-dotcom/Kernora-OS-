#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

rm -f "$state/enabled"
"$session_dir/kdp-session" || fail "kdp-session failed"
happened 'plasma\nkwin --xwayland'
clean
exit 0
