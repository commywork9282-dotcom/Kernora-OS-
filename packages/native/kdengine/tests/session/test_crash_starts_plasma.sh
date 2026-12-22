#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

for how in crash sleep; do
  : > "$state/enabled"
  printf '0\n' > "$state/attempts"
  : > "$events"
  KDP_FAKE_ENGINE=$how KDP_FAKE_ENGINE_SECONDS=0.5 KDP_FAKE_ENGINE_STATUS=139 /usr/bin/timeout 10 "$session_dir/kdp-session" || fail "kdp-session failed"
  happened 'plasma\nengine\nplasma\nkwin --xwayland'
  [ "$(cat "$state/attempts")" = 1 ] || fail "attempt not counted"
  [ -e "$state/enabled" ] || fail "enabled removed on a single crash"
  clean
done
exit 0
