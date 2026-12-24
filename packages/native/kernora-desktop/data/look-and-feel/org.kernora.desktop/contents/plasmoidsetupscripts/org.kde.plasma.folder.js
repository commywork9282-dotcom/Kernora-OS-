if (applet.id === containment.id) {
    var source = null;
    desktops().forEach(function (desktop) {
        if (desktop.id !== containment.id && desktop.screen >= 0 && (!source || desktop.screen < source.screen)) {
            source = desktop;
        }
    });
    if (source) {
        var group = ["Wallpaper", source.wallpaperPlugin, "General"];
        source.currentConfigGroup = group;
        containment.currentConfigGroup = group;
        source.configKeys.forEach(function (key) {
            containment.writeConfig(key, source.readConfig(key));
        });
        containment.wallpaperPlugin = source.wallpaperPlugin;
    }
}
