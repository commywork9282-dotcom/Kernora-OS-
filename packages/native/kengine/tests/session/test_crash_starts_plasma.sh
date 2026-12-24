#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

saved() {
  n=0
  until ls "$logdir"/*-crash/drm >/dev/null 2>&1; do
    n=$((n + 1))
    [ "$n" -lt 50 ] || fail "the logs were not saved"
    sleep 0.1
  done
}

for how in crash sleep gives-up; do
  : > "$state/enabled"
  : > "$XDG_RUNTIME_DIR/kdp-protected"
  printf '0\n' > "$state/attempts"
  : > "$events"
  rm -rf "$logdir"
  KDP_FAKE_ENGINE=$how KDP_FAKE_ENGINE_SECONDS=0.5 KDP_FAKE_ENGINE_STATUS=139 /usr/bin/timeout 10 "$session_dir/kdp-session" || fail "kdp-session failed"
  happened 'plasma\nengine\nsettled\nplasma\nkwin --xwayland'
  [ "$(cat "$state/attempts")" = 1 ] || fail "attempt not counted"
  [ -e "$state/enabled" ] || fail "enabled removed on a single crash"
  saved
  clean
done

: > "$state/enabled"
printf '0\n' > "$state/attempts"
: > "$events"
rm -rf "$logdir"
KDP_FAKE_LOCKED=1 KDP_FAKE_ENGINE=crash /usr/bin/timeout 10 "$session_dir/kdp-session"
[ "$?" = 2 ] || fail "SDDM takes 0 for a clean logout and 1 for a wrong password, and shows no login screen after 1"
saved
happened 'plasma\nengine'
[ ! -e "$XDG_RUNTIME_DIR/kdp-protected" ] || fail "lock marker survived logout"
[ ! -e "$state/enabled" ] || fail "the next login would retry the crashed engine"
clean
exit 0
