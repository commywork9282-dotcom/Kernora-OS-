#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

: > "$state/enabled"
printf '1\n' > "$state/attempts"
export KDP_FAKE_ENGINE=sleep
export KDP_FAKE_ENGINE_SECONDS=4
export KDP_FAKE_ENGINE_STATUS=0
export KDP_HEALTHY_SECONDS=1

"$session_dir/kdp-session" &
spid=$!
i=0
while [ "$i" -lt 30 ]; do
  if [ "$(cat "$state/attempts" 2>/dev/null)" = 0 ]; then
    break
  fi
  sleep 0.1
  i=$((i + 1))
done
[ "$(cat "$state/attempts")" = 0 ] || fail "attempts not reset after healthy time"
wait "$spid" || fail "kdp-session failed"
grep -Fxq engine "$events" || fail "engine did not start"
if grep -Fxq plasma "$events"; then
  fail "plasma started after a healthy run"
fi
exit 0
