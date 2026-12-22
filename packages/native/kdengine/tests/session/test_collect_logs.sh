#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

mkdir -p "$KDP_TEST_ROOT/var/log/kernora"
printf 'engine log\n' > "$KDP_TEST_ROOT/var/log/kernora/kdengine.log"

KDP_FAKE_JOURNALCTL=fail "$session_dir/kdp-collect-logs" keys || fail "collect failed on step failure"
count=$(ls -1 "$logdir" | wc -l)
[ "$count" = 1 ] || fail "expected one directory, got $count"
dir=$(ls -1 "$logdir")
case "$dir" in
  *-keys) ;;
  *) fail "bad directory name: $dir" ;;
esac
[ "$(stat -c %a "$logdir/$dir")" = 700 ] || fail "directory mode is not 700"
for f in journal kernel engine.log packages drm; do
  [ -e "$logdir/$dir/$f" ] || fail "missing $f after step failure"
done
grep -q kdengine "$logdir/$dir/packages" || fail "packages output wrong"
grep -q 'engine log' "$logdir/$dir/engine.log" || fail "engine log not copied"

rm -rf "$logdir"
mkdir -p "$logdir"
KDP_FAKE_JOURNALCTL=hang /usr/bin/timeout 10 "$session_dir/kdp-collect-logs" keys || fail "collect hung or failed"
count=$(ls -1 "$logdir" | wc -l)
[ "$count" = 1 ] || fail "expected one directory after hang"
dir=$(ls -1 "$logdir")
[ -e "$logdir/$dir/packages" ] || fail "steps after a hang did not run"

rm -rf "$logdir"
mkdir -p "$logdir"
KDP_FAKE_JOURNALCTL=ok
first=
i=0
while [ "$i" -lt 6 ]; do
  "$session_dir/kdp-collect-logs" keys || fail "collect failed in rotation"
  if [ "$i" = 0 ]; then
    first=$(ls -1 "$logdir")
  fi
  i=$((i + 1))
done
count=$(ls -1 "$logdir" | wc -l)
[ "$count" = 5 ] || fail "expected 5 directories, got $count"
[ -e "$logdir/$first" ] && fail "oldest directory was not removed"
exit 0
