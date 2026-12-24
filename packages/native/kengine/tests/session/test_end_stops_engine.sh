#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
. "$here/common.sh"

cat > "$fakebin/kdp-supervise" <<'EOS'
#!/bin/sh
printf '%s\n' "$*" > "$KDP_TEST_EVENTS"
echo $$ > "$KDP_TEST_EVENTS.pid"
exec sleep 20
EOS

: > "$state/enabled"
"$session_dir/kdp-session" &
session=$!
i=0
while [ ! -s "$events.pid" ] && [ "$i" -lt 50 ]; do
  sleep 0.1
  i=$((i + 1))
done
engine=$(cat "$events.pid")
[ "$(cat "$events")" = '--engine kengine --announce kdp-announce kdp-bridge --desk kdp-desk' ] || fail "the engine got the wrong arguments: $(cat "$events")"
[ -f "$unit" ] && [ "$(cat "$mark")" = 5 ] || fail "the place of KWin is not taken"
kill "$session"
wait "$session" || fail "the session did not end cleanly"
kill -0 "$engine" 2>/dev/null && fail "the engine is still running"
grep -q -E '^(plasma|kwin)' "$events" && fail "plasma started after the end of the session"
clean
exit 0
