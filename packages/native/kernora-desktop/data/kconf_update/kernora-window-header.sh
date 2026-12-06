#!/bin/sh
config=${XDG_CONFIG_HOME:-$HOME/.config}
generation=$(sed -n 's/^generation=//p' "$config/kernorarc" 2>/dev/null | head -n 1)
library=org.kernora.decoration
case $generation in
  md1|md2) library=org.kde.kwin.aurorae ;;
esac
if [ "$library" = org.kernora.decoration ]; then
  set -- /usr/lib/*/qt6/plugins/org.kde.kdecoration3/org.kernora.decoration.so
  [ -e "$1" ] || library=org.kde.kwin.aurorae
fi
kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key library "$library"
dbus-send --session --type=method_call --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure >/dev/null 2>&1
exit 0
