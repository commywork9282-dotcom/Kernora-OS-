function bare(desktop) {
    if (desktop.wallpaperPlugin !== "org.kde.image") {
        return false;
    }
    desktop.currentConfigGroup = ["Wallpaper", "org.kde.image", "General"];
    return String(desktop.readConfig("Image", "")) === "";
}

var source = null;
desktops().forEach(function (desktop) {
    if (!bare(desktop) && (!source || desktop.id < source.id)) {
        source = desktop;
    }
});
desktops().forEach(function (desktop) {
    if (!bare(desktop)) {
        return;
    }
    if (!source) {
        desktop.wallpaperPlugin = "org.kernora.shapes";
        return;
    }
    var group = ["Wallpaper", source.wallpaperPlugin, "General"];
    source.currentConfigGroup = group;
    desktop.currentConfigGroup = group;
    source.configKeys.forEach(function (key) {
        desktop.writeConfig(key, source.readConfig(key));
    });
    desktop.wallpaperPlugin = source.wallpaperPlugin;
});
