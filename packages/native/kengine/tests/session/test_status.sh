#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

says() {
  [ "$("$session_dir/kdp-mode" status)" = "$(printf "$1")" ] || fail "status is not: $1"
}

says 'off\nattempts 0'
"$session_dir/kdp-mode" on || fail "on failed"
says 'on\nattempts 0'
"$session_dir/kdp-mode" attempt || fail "attempt failed"
echo 5 > "$XDG_RUNTIME_DIR/kdp-session"
says 'on\nattempts 1\nrunning'
echo 4 > "$XDG_RUNTIME_DIR/kdp-session"
says 'on\nattempts 1'
"$session_dir/kdp-mode" off crash || fail "off failed"
rm "$XDG_RUNTIME_DIR/kdp-session"
says "off\\nattempts 1\\nlast $(cat "$state/last-rescue")"
case "$(cat "$state/last-rescue")" in *' crash') ;; *) fail "the reason is missing" ;; esac

unset KDP_TEST_ROOT
[ "$(id -u)" -eq 0 ] || "$session_dir/kdp-mode" status > /dev/null || fail "status needs rights"
[ "$(id -u)" -eq 0 ] || ! "$session_dir/kdp-mode" healthy 2> /dev/null || fail "healthy needs no rights"
exit 0
