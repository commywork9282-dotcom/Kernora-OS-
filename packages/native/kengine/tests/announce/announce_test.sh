#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
set -u
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export WORK="$work" ANNOUNCE="$1" XDG_DATA_DIRS="$work/share"
mkdir -p "$work/share/dbus-1/services"
printf '[D-BUS Service]\nName=org.kernora.Asked\nExec=/bin/sh -c "env > %s/asked"\n' "$work" > "$work/share/dbus-1/services/org.kernora.Asked.service"
printf '[D-BUS Service]\nName=org.kernora.Again\nExec=/bin/sh -c "env > %s/again"\n' "$work" > "$work/share/dbus-1/services/org.kernora.Again.service"
unset WAYLAND_DISPLAY DISPLAY XAUTHORITY

cat > "$work/inside" <<'EOS'
fail() { echo "$*" >&2; exit 1; }
owner() { dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.kde.KWinWrapper; }
owner | grep -q false || fail "the name is taken before the start"
mkfifo "$WORK/words" "$WORK/more"
"$ANNOUNCE" < "$WORK/words" 2> "$WORK/errors" &
announce=$!
exec 7> "$WORK/words"
sleep 0.3
owner | grep -q false || fail "the name is taken before there is a display"
printf 'WAYLAND_DISPLAY=wayland-7\nDISPLAY=\nPATH=/nowhere\n' >&7
sleep 0.2
owner | grep -q false || fail "the name is taken for half a message"
printf '\n' >&7
n=0
until owner | grep -q true; do
  n=$((n + 1)); [ "$n" -lt 50 ] || fail "the name was never taken: $(cat "$WORK/errors")"
  sleep 0.1
done
dbus-send --session --dest=org.kernora.Asked / org.kernora.Asked.Hello
n=0
until [ -s "$WORK/asked" ]; do
  n=$((n + 1)); [ "$n" -lt 50 ] || fail "the service was not started"
  sleep 0.1
done
sleep 0.1
grep -Fxq WAYLAND_DISPLAY=wayland-7 "$WORK/asked" || fail "services do not know the display"
grep -q '^DISPLAY=' "$WORK/asked" && fail "an empty variable was passed on"
grep -Fxq PATH=/nowhere "$WORK/asked" && fail "a variable that is none of its business was passed on"
printf 'WAYLAND_DISPLAY=wayland-8\n\n' | "$ANNOUNCE" 2>/dev/null && fail "a second one took the place too"
printf 'WAYLAND_DISPLAY=wayland-7\nXAUTHORITY=/new\n\n' >&7
n=0
until grep -Fxq XAUTHORITY=/new "$WORK/again" 2>/dev/null; do
  n=$((n + 1)); [ "$n" -lt 50 ] || fail "news did not arrive"
  dbus-send --session --dest=org.kernora.Again / org.kernora.Again.Hello
  sleep 0.1
done
owner | grep -q true || fail "the name was lost with the news"
exec 7>&-
wait "$announce" || fail "a normal end is reported as a failure"
owner | grep -q false || fail "the name is still taken after the end"
"$ANNOUNCE" < "$WORK/more" 2>/dev/null 7>&- &
announce=$!
exec 7> "$WORK/more"
sleep 0.2
kill -TERM "$announce"
wait "$announce" || fail "an ordered end is reported as a failure"
exit 0
EOS
timeout 30 dbus-run-session -- sh "$work/inside"
