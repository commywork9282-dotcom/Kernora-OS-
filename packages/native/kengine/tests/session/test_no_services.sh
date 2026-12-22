#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

if [ "$(id -u)" -ne 0 ]; then
  : > "$state/enabled"
  printf '0\n' > "$state/attempts"
  KDP_FAKE_SYSTEMCTL=nouser "$session_dir/kdp-session" || fail "kdp-session failed"
  happened 'plasma\nkwin --xwayland'
  clean
fi
exit 0
