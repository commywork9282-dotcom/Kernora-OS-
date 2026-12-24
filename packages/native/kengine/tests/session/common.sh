#!/bin/sh
# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
set -u

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
session_dir=$(CDPATH= cd -- "$here/../../session" && pwd)
work=$(mktemp -d)
fakebin="$work/fakebin"
mkdir -p "$fakebin"
export KDP_TEST_ROOT="$work/root"
state="$KDP_TEST_ROOT/var/lib/kernora/kdp"
logdir="$KDP_TEST_ROOT/var/log/kernora/kdp"
events="$work/events"
export KDP_TEST_EVENTS="$events"
export KDP_TEST_RESCUE_ACTIVE="$work/rescue.active"
export XDG_RUNTIME_DIR="$work/run" XDG_SESSION_ID=5
unit="$XDG_RUNTIME_DIR/systemd/user/plasma-kwin_wayland.service.d/kdp.conf"
mark="$XDG_RUNTIME_DIR/kdp-session"
mkdir -p "$state" "$logdir" "$XDG_RUNTIME_DIR"
: > "$events"
export PATH="$session_dir:$fakebin:$PATH"

cleanup() {
  rm -rf "$work"
}
trap cleanup EXIT

fail() {
  echo "$*" >&2
  exit 1
}

cat > "$fakebin/startplasma-wayland" <<'EOF'
#!/bin/sh
printf 'plasma\n' >> "$KDP_TEST_EVENTS"
rm -f "$XDG_RUNTIME_DIR/unit.failed"
line='kwin_wayland_wrapper --xwayland'
after=
unit="$XDG_RUNTIME_DIR/systemd/user/plasma-kwin_wayland.service.d/kdp.conf"
if [ -f "$XDG_RUNTIME_DIR/unit.loaded" ] && [ -f "$unit" ]; then
  line=$(sed -n 's|^ExecStart=.*/||p' "$unit")
  after=$(sed -n 's|^ExecStartPost=||p' "$unit" | sed "s|%t|$XDG_RUNTIME_DIR|")
fi
$line &
child=$!
echo "$child" > "$XDG_RUNTIME_DIR/unit.pid"
eval "$after"
trap 'kill "$child" 2>/dev/null; wait "$child"; rm -f "$XDG_RUNTIME_DIR/unit.pid"; exit 0' TERM
wait "$child" || : > "$XDG_RUNTIME_DIR/unit.failed"
rm -f "$XDG_RUNTIME_DIR/unit.pid"
case "$line" in
  kdp-start*) [ "${KDP_FAKE_ENGINE:-ok}" != gives-up ] || { sleep 20 & child=$!; wait "$child"; } ;;
esac
EOF

cat > "$fakebin/kwin_wayland_wrapper" <<'EOF'
#!/bin/sh
printf 'kwin %s\n' "$*" >> "$KDP_TEST_EVENTS"
EOF

cat > "$fakebin/pkexec" <<'EOF'
#!/bin/sh
program=$1
shift
case "$program" in
  */kdp-mode|kdp-mode) program=kdp-mode ;;
esac
exec "$program" "$@"
EOF

cat > "$fakebin/kdp-supervise" <<'EOF'
#!/bin/sh
printf 'engine\n' >> "$KDP_TEST_EVENTS"
[ -z "${KDP_FAKE_LOCKED:-}" ] || : > "$XDG_RUNTIME_DIR/kdp-protected"
[ "${KDP_FAKE_LOCKED:-}" != sealed ] || : > "$XDG_RUNTIME_DIR/unit.sealed"
case "${KDP_FAKE_ENGINE:-ok}" in
  crash) exit 1 ;;
  gives-up) printf 'failed\n' > "$XDG_RUNTIME_DIR/kdp-failed"; exit 1 ;;
  sleep)
    sleep "${KDP_FAKE_ENGINE_SECONDS:-3}"
    exit "${KDP_FAKE_ENGINE_STATUS:-0}"
    ;;
  *) exit 0 ;;
esac
EOF

cat > "$fakebin/systemctl" <<'EOF'
#!/bin/sh
if [ "$1" = --user ]; then
  case "$2" in
    daemon-reload)
      [ ! -f "$XDG_RUNTIME_DIR/unit.sealed" ] || exit 1
      [ "${KDP_FAKE_SYSTEMCTL:-ok}" = nouser ] && exit 1
      if [ -f "$XDG_RUNTIME_DIR/systemd/user/plasma-kwin_wayland.service.d/kdp.conf" ]; then
        : > "$XDG_RUNTIME_DIR/unit.loaded"
      else
        rm -f "$XDG_RUNTIME_DIR/unit.loaded"
      fi
      ;;
    stop)
      case " $* " in *" plasma-workspace.target "*" graphical-session.target "*) printf 'settled\n' >> "$KDP_TEST_EVENTS" ;; esac
      ;;
    is-active)
      [ "$3" = plasma-kwin_wayland.service ] || exit 4
      if [ -f "$XDG_RUNTIME_DIR/unit.pid" ]; then
        echo active
      elif [ -f "$XDG_RUNTIME_DIR/unit.failed" ] && [ "${KDP_FAKE_ENGINE:-ok}" != gives-up ]; then
        echo failed; exit 3
      else
        echo inactive; exit 3
      fi
      ;;
  esac
  exit 0
fi
action=$1
shift
case "$action" in
  enable)
    if [ -e "$KDP_TEST_ROOT/var/lib/kernora/kdp/enabled" ]; then
      exit 1
    fi
    [ "${KDP_FAKE_SYSTEMCTL:-ok}" = fail ] && exit 1
    touch "$KDP_TEST_RESCUE_ACTIVE"
    exit 0
    ;;
  is-active)
    [ "${KDP_FAKE_SYSTEMCTL:-ok}" = inactive ] && exit 3
    [ "${KDP_FAKE_SYSTEMCTL:-ok}" = fail ] && exit 3
    [ -f "$KDP_TEST_RESCUE_ACTIVE" ] && exit 0
    exit 3
    ;;
  *) exit 0 ;;
esac
EOF

cat > "$fakebin/journalctl" <<'EOF'
#!/bin/sh
case "${KDP_FAKE_JOURNALCTL:-ok}" in
  fail) exit 1 ;;
  hang) sleep 30; exit 0 ;;
esac
case "$*" in
  *'-t kengine'*) printf 'engine line\n' ;;
  *) printf 'journal line\n' ;;
esac
EOF

cat > "$fakebin/dpkg-query" <<'EOF'
#!/bin/sh
printf 'kengine 0.1.0\n'
EOF

cat > "$fakebin/timeout" <<'EOF'
#!/bin/sh
seconds=$1
shift
"$@" &
pid=$!
( sleep "${KDP_FAKE_TIMEOUT_SECONDS:-0.2}"; kill -9 "$pid" 2>/dev/null ) &
watcher=$!
wait "$pid"
status=$?
kill "$watcher" 2>/dev/null
exit "$status"
EOF

chmod +x "$fakebin"/*

clean() {
  [ ! -e "$unit" ] || fail "the service of KWin is still replaced"
  [ ! -e "$mark" ] || fail "the mark of the session is still there"
  [ ! -e "$XDG_RUNTIME_DIR/kdp-failed" ] || fail "the mark of the failure is still there"
  [ ! -e "$XDG_RUNTIME_DIR/unit.loaded" ] || fail "the services were not read again"
}

happened() {
  [ "$(cat "$events")" = "$(printf "$1")" ] || fail "expected '$1', got: $(cat "$events")"
}
