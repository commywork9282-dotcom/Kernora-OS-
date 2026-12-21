#!/bin/sh
own=${XDG_CONFIG_HOME:-$HOME/.config}/kwinrc
if [ "$(kreadconfig6 --file "$own" --group Plugins --key blurEnabled --default true)" = false ]; then
    kwriteconfig6 --file "$own" --group Plugins --key kernorablurEnabled false
fi
kwriteconfig6 --file "$own" --group Plugins --key blurEnabled --delete
exit 0
