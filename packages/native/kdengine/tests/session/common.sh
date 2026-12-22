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
mkdir -p "$state" "$logdir"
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

cat > "$fakebin/kdengine" <<'EOF'
#!/bin/sh
printf 'engine\n' >> "$KDP_TEST_EVENTS"
case "${KDP_FAKE_ENGINE:-ok}" in
  crash) exit 1 ;;
  sleep)
    sleep "${KDP_FAKE_ENGINE_SECONDS:-3}"
    exit "${KDP_FAKE_ENGINE_STATUS:-0}"
    ;;
  *) exit 0 ;;
esac
EOF

cat > "$fakebin/systemctl" <<'EOF'
#!/bin/sh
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
  *'-t kdengine'*) printf 'engine line\n' ;;
  *) printf 'journal line\n' ;;
esac
EOF

cat > "$fakebin/dpkg-query" <<'EOF'
#!/bin/sh
printf 'kdengine 0.1.0\n'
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
