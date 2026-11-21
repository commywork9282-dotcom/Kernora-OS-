#!/bin/sh
kwriteconfig6 --file kglobalshortcutsrc --group kwin --key Overview "none,Meta+W,Overview"
kwriteconfig6 --file kglobalshortcutsrc --group kwin --key "Kernora Recents" "Meta+W,Meta+W,Recents"
kwriteconfig6 --file kwinrc --group Plugins --key overviewEnabled false
exit 0
