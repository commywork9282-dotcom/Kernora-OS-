/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import org.kernora.m3
import org.kernora.ui
import org.kernora.system

FocusScope {
    id: app

    property bool closable: true
    property color background: M3.surfaceContainer
    signal closeRequested()

    function showMessage(text: string, actionText: string, action: var): void {
        const window = QQC2.ApplicationWindow.window;
        if (window && window.showMessage) {
            window.showMessage(text, actionText, action);
        }
    }

    property string screen: "lock"
    property string option: ""
    readonly property bool inOption: option.length > 0
    property string shownOption: ""
    property real sheetShown: 0
    property bool applyBusy: false
    property string route: "main"
    property var history: []
    property var collection: null
    property var previewItem: null
    property bool applying: false
    property bool setting: false
    property bool forward: true
    property date now: new Date()
    readonly property bool compactBar: route === "collection" || route === "preview"
    readonly property real columnWidth: Math.min(page.width - 32, header.cardWidth + 64)

    readonly property var colours: Appearance.colours()
    readonly property string appletsrc: "plasma-org.kde.plasma.desktop-appletsrc"
    property string homeImage: ""
    property string lockImage: ""
    property string homePlugin: ""
    property string lockPlugin: ""
    readonly property var liveWallpapers: Files.liveWallpapers()
    function sceneOf(plugin: string): string {
        const live = liveWallpapers.find(w => w.id === plugin);
        return live ? String(live.scene) : "";
    }
    property var wallpapers: Files.wallpapers()
    readonly property var wallpaperColourIds: homeImage.length === 0 ? [] : Appearance.wallpaperColours(homeImage)
    readonly property var wallpaperColours: wallpaperColourIds.map(id => colours.find(c => c.id === id)).filter(c => c !== undefined)
    readonly property bool followsWallpaper: Appearance.colourSource === "wallpaper" && wallpaperColourIds.indexOf(baseOf(Appearance.colour)) >= 0

    property string stagedColour: ""
    property string stagedSource: ""
    property bool stagedDark: false
    property string pickedStyle: ""
    readonly property string previewColour: coloursSheet.screen === "variant" && coloursSheet.tempStyle.length > 0
                                            ? withStyle(baseOf(stagedColour), coloursSheet.tempStyle) : stagedColour
    readonly property var stagedSwatch: {
        if (coloursSheet.freeform) {
            const custom = Appearance.customColour(coloursSheet.liveHue);
            return custom && custom.dark ? (stagedDark ? custom.dark : custom.light) : ({});
        }
        const entry = colourEntry(previewColour);
        const modes = entry && entry.styles ? entry.styles[styleOf(previewColour)] : null;
        const roles = modes ? modes[stagedDark ? "dark" : "light"] : null;
        if (roles) {
            return { primary: roles.primary, secondaryContainer: roles.secondaryContainer, tertiary: roles.tertiary };
        }
        return entry && entry.dark ? (stagedDark ? entry.dark : entry.light) : ({});
    }
    function baseOf(id: string): string {
        return id.replace(/-(spritz|vibrant|expressive)$/, "");
    }
    function styleOf(id: string): string {
        const found = /-(spritz|vibrant|expressive)$/.exec(id);
        return found ? found[1] : "tonal-spot";
    }
    function withStyle(base: string, style: string): string {
        return style === "tonal-spot" ? base : base + "-" + style;
    }
    function colourEntry(id: string): var {
        const base = baseOf(id);
        const custom = /^custom-([0-9]{1,3})$/.exec(base);
        return custom ? Appearance.customColour(Number(custom[1])) : colours.find(c => c.id === base);
    }
    property string stagedStyle: "default"
    property string stagedShape: "circle"
    property bool stagedOriginal: false
    readonly property var iconShapes: ["circle", "square", "four_sided_cookie", "seven_sided_cookie", "arch"]
    readonly property string iconStyle: String(styleConfig.value) === "minimal" || (String(styleConfig.value).length === 0 && String(themedConfig.value) === "true")
                                        ? "minimal" : "default"
    readonly property string iconShape: iconShapes.indexOf(String(shapeConfig.value)) >= 0 ? String(shapeConfig.value) : "circle"
    readonly property bool originalIcons: String(originalConfig.value) === "true"
    readonly property bool canApply: option === "colours"
        ? (previewColour !== Appearance.colour || stagedSource !== currentSource() || stagedDark !== Appearance.dark)
        : option === "icons" ? (stagedOriginal !== originalIcons || (!stagedOriginal && (stagedStyle !== iconStyle || stagedShape !== iconShape)))
        : option === "shortcuts" ? (stagedStart !== shortcutStart || stagedEnd !== shortcutEnd)
        : option === "clock" ? (stagedFace !== clockFace || stagedPreset !== clockPreset || stagedRound !== clockRound || stagedClockColour !== clockColour
                                || stagedTone !== clockTone || stagedLarge !== clockLarge)
        : false

    component ClockKey: ConfigEntry {
        file: "kernorarc"
        group: "LockClock"
    }
    ClockKey { id: faceConfig; key: "style"; defaultValue: "flex" }
    ClockKey { id: presetConfig; key: "preset"; defaultValue: MClockStyle.defaultPreset }
    ClockKey { id: roundConfig; key: "round"; defaultValue: "true" }
    ClockKey { id: clockColourConfig; key: "colour"; defaultValue: "default" }
    ClockKey { id: toneConfig; key: "tone"; defaultValue: MClockStyle.defaultTone }
    ClockKey { id: largeConfig; key: "large"; defaultValue: "true" }

    readonly property string clockFace: MClockStyle.validFace(String(faceConfig.value))
    readonly property int clockPreset: Math.max(0, Math.min(MClockStyle.presets.length - 1, Number(presetConfig.value)))
    readonly property bool clockRound: String(roundConfig.value) !== "false"
    readonly property string clockColour: MClockStyle.find(String(clockColourConfig.value)) ? String(clockColourConfig.value) : "default"
    readonly property int clockTone: Math.max(0, Math.min(100, Number(toneConfig.value)))
    readonly property bool clockLarge: String(largeConfig.value) !== "false"

    ConfigEntry { id: startConfig; file: "kernorarc"; group: "LockShortcuts"; key: "start"; defaultValue: "dnd" }
    ConfigEntry { id: endConfig; file: "kernorarc"; group: "LockShortcuts"; key: "end"; defaultValue: "mute" }
    readonly property var shortcutKinds: ["none", "dnd", "mute"]
    readonly property string shortcutStart: shortcutKinds.indexOf(String(startConfig.value)) >= 0 ? String(startConfig.value) : "none"
    readonly property string shortcutEnd: shortcutKinds.indexOf(String(endConfig.value)) >= 0 ? String(endConfig.value) : "none"
    property string stagedStart: "dnd"
    property string stagedEnd: "mute"
    readonly property string shownStart: shownOption === "shortcuts" ? stagedStart : shortcutStart
    readonly property string shownEnd: shownOption === "shortcuts" ? stagedEnd : shortcutEnd

    function shortcutName(kind: string): string {
        return kind === "dnd" ? i18n("Do Not Disturb") : kind === "mute" ? i18n("Mute") : "";
    }
    function shortcutIcon(kind: string): string {
        return kind === "dnd" ? "do-not-disturb" : kind === "mute" ? "audio-volume-muted" : "";
    }
    function shortcutsSummary(): string {
        const names = [shortcutName(shortcutStart), shortcutName(shortcutEnd)].filter(n => n.length > 0);
        if (names.length === 2) {
            return i18nc("first shortcut, second shortcut", "%1, %2", names[0], names[1]);
        }
        return names.length === 1 ? names[0] : i18n("None");
    }

    property string stagedFace: "flex"
    property int stagedPreset: MClockStyle.defaultPreset
    property bool stagedRound: true
    property string stagedClockColour: "default"
    property int stagedTone: MClockStyle.defaultTone
    property bool stagedLarge: true
    readonly property bool clockStaged: shownOption === "clock"
    readonly property var clockShown: clockStaged
        ? { face: stagedFace, preset: stagedPreset, round: stagedRound, colour: stagedClockColour, tone: stagedTone, large: stagedLarge, weather: clockWeather, start: shownStart, end: shownEnd }
        : { face: clockFace, preset: clockPreset, round: clockRound, colour: clockColour, tone: clockTone, large: clockLarge, weather: clockWeather, start: shownStart, end: shownEnd }

    Settings {
        id: weatherCache
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernorarc"
        category: "Weather"
        property var nowTemperature
        property var nowCode
        property var nowDay
        property var nowTime
    }
    readonly property var clockWeather: MClockStyle.weather(weatherCache.nowTemperature, weatherCache.nowCode, weatherCache.nowDay, weatherCache.nowTime)

    function toggleClockShape(): void {
        if (stagedFace !== "flex") {
            return;
        }
        stagedRound = !stagedRound;
        const shape = stagedRound ? i18n("round") : i18n("sharp");
        app.showMessage(i18n("Style changed to %1. Tap again to undo.", shape), "", null);
    }

    ConfigEntry {
        id: originalConfig
        file: "kernorarc"
        group: "Icons"
        key: "originalShapes"
        defaultValue: "false"
    }

    ConfigEntry {
        id: themedConfig
        file: "kernorarc"
        group: "Icons"
        key: "themedApps"
        defaultValue: "false"
    }

    ConfigEntry {
        id: styleConfig
        file: "kernorarc"
        group: "Icons"
        key: "style"
        defaultValue: ""
    }

    ConfigEntry {
        id: shapeConfig
        file: "kernorarc"
        group: "Icons"
        key: "shape"
        defaultValue: "circle"
    }

    function iconsSummary(): string {
        if (originalIcons) {
            return i18nc("icon shape, icon theme", "%1, %2", i18n("Original"), i18n("default"));
        }
        const names = {
            circle: i18n("Circle"),
            square: i18n("Square"),
            four_sided_cookie: i18n("Four-sided cookie"),
            seven_sided_cookie: i18n("Seven-sided cookie"),
            arch: i18n("Arch")
        };
        const theme = iconStyle === "minimal" ? i18n("minimal") : i18n("default");
        return i18nc("icon shape, icon theme", "%1, %2", names[iconShape], theme);
    }

    function currentSource(): string {
        return followsWallpaper ? "wallpaper" : "preset";
    }

    function isDesktop(group: string): bool {
        const containment = Config.read(appletsrc, group, "plugin", "");
        return containment === "org.kde.desktopcontainment" || containment === "org.kde.plasma.folder";
    }

    function readWallpaper(): void {
        homePlugin = "org.kernora.shapes";
        homeImage = "";
        for (const id of Config.groupList(appletsrc, "Containments")) {
            const group = "Containments/" + id;
            const plugin = Config.read(appletsrc, group, "wallpaperplugin", "");
            if (plugin.length === 0 || !isDesktop(group)) {
                continue;
            }
            homePlugin = plugin;
            homeImage = Files.wallpaperPicture(Config.read(appletsrc, group + "/Wallpaper/org.kde.image/General", "Image", ""), Appearance.dark);
            break;
        }
        lockPlugin = Config.read("kscreenlockerrc", "Greeter", "WallpaperPlugin", "");
        if (lockPlugin.length === 0) {
            lockPlugin = homePlugin;
        }
        lockImage = lockPlugin === "org.kde.image"
            ? Files.wallpaperPicture(Config.read("kscreenlockerrc", "Greeter/Wallpaper/org.kde.image/General", "Image", ""), Appearance.dark)
            : homeImage;
    }

    readonly property var collections: {
        const names = {
            "landscapes": i18n("Landscapes"),
            "earth": i18n("Earth"),
            "art": i18n("Art"),
            "curated": i18n("Curated"),
            "culture": i18n("Culture"),
            "life": i18n("Life"),
            "motif": i18n("Motif"),
            "textures": i18n("Textures"),
            "minerals": i18n("Minerals"),
            "cityscapes": i18n("Cityscapes"),
            "for-fun": i18n("For fun"),
            "solid-colors": i18n("Solid colours")
        };
        const result = [];
        if (liveWallpapers.length > 0) {
            result.push({ id: "live", name: i18n("Live wallpapers"), live: true, items: liveWallpapers });
        }
        for (const id of Object.keys(names)) {
            const items = wallpapers.filter(w => w.category === id);
            if (items.length > 0) {
                result.push({ id: id, name: names[id], live: false, items: items });
            }
        }
        const other = wallpapers.filter(w => !(w.category in names));
        if (other.length > 0) {
            result.push({ id: "other", name: i18n("More wallpapers"), live: false, items: other });
        }
        return result;
    }

    function collectionOf(item: var): string {
        if (item.scene) {
            return i18n("Live wallpapers");
        }
        const found = collections.find(c => !c.live && c.items.some(w => String(w.image) === String(item.image)));
        return found ? found.name : "";
    }

    function isApplied(item: var): bool {
        if (item.scene) {
            return item.id === homePlugin;
        }
        return homePlugin === "org.kde.image" && String(item.image) === homeImage;
    }

    readonly property var suggested: {
        const list = [];
        const current = liveWallpapers.find(w => w.id === homePlugin);
        if (current) {
            list.push(current);
        } else if (homeImage.length > 0) {
            const known = wallpapers.find(w => String(w.image) === homeImage);
            list.push(known || { name: i18n("Current wallpaper"), image: homeImage, preview: homeImage });
        }
        for (const item of wallpapers) {
            if (list.length >= 6) {
                break;
            }
            if (String(item.image) !== homeImage) {
                list.push(item);
            }
        }
        return list;
    }

    function go(next: string): void {
        forward = true;
        history = history.concat([route]);
        route = next;
    }

    function openCollection(entry: var): void {
        collection = entry;
        go("collection");
    }

    function openPreview(item: var): void {
        previewItem = item;
        applying = false;
        go("preview");
    }

    function liveOption(plugin: string, key: string, fallback: var): var {
        for (const id of Config.groupList(appletsrc, "Containments")) {
            if (!isDesktop("Containments/" + id)) {
                continue;
            }
            const value = Config.read(appletsrc, "Containments/" + id + "/Wallpaper/" + plugin + "/General", key, "");
            if (value !== null && value !== undefined && value !== "") {
                return value;
            }
        }
        return fallback;
    }

    function setLiveOption(plugin: string, key: string, value: var): void {
        const literal = typeof value === "string" ? "'" + value + "'" : String(value);
        DBus.call("session", "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "evaluateScript",
                  [{ type: "s", value: "for (const d of desktops()) { "
                      + "d.currentConfigGroup = ['Wallpaper', '" + plugin + "', 'General']; d.writeConfig('" + key + "', " + literal + "); }" }],
                  null);
    }

    function applyWallpaper(): void {
        const item = previewItem;
        if (!item || setting) {
            return;
        }
        const lock = applyView.lockChecked;
        const home = applyView.homeChecked;
        const live = !!item.scene;
        setting = true;
        if (home) {
            if (Accounts.administrator) {
                Files.syncGreeterBackground(live ? item.id : "org.kde.image", live ? "" : item.image);
            }
            if (live) {
                Files.setLiveWallpaper(item.id);
            } else {
                Files.setWallpaper(item.image);
                Appearance.followWallpaper(String(item.image), ok => {
                    if (!ok) {
                        app.showMessage(i18n("The colour could not be changed."), "", null);
                    }
                });
            }
        }
        if (lock) {
            if (live) {
                Files.setLockScreenPlugin(item.id);
            } else {
                Files.setLockScreenWallpaper(item.image);
            }
        }
        settle.restart();
    }

    function finishApply(): void {
        forward = false;
        setting = false;
        applying = false;
        previewItem = null;
        collection = null;
        history = [];
        route = "main";
        readWallpaper();
    }

    Timer {
        id: settle
        interval: 300
        onTriggered: {
            if (!Appearance.busy) {
                app.finishApply();
            }
        }
    }

    function openOption(name: string): void {
        if (name === "colours") {
            coloursSheet.reset();
            stagedColour = Appearance.colour;
            stagedSource = currentSource();
            stagedDark = Appearance.dark;
            pickedStyle = "";
        } else if (name === "icons") {
            stagedStyle = originalIcons ? "default" : iconStyle;
            stagedShape = iconShape;
            stagedOriginal = originalIcons;
        } else if (name === "shortcuts") {
            stagedStart = shortcutStart;
            stagedEnd = shortcutEnd;
        } else if (name === "clock") {
            stagedFace = clockFace;
            stagedPreset = clockPreset;
            stagedRound = clockRound;
            stagedClockColour = clockColour;
            stagedTone = clockTone;
            stagedLarge = clockLarge;
        }
        option = name;
        if (name === "colours") {
            revealSheet(coloursSheet.targetHeight, 400);
        } else if (page.contentY > 0) {
            scrollTop.from = page.contentY;
            scrollTop.restart();
        }
    }

    function revealSheet(height: real, duration: int): void {
        const to = Math.max(0, header.height + height + 24 - page.height);
        if (Math.abs(page.contentY - to) < 1) {
            return;
        }
        scrollTop.stop();
        sheetScroll.from = page.contentY;
        sheetScroll.to = to;
        sheetScroll.duration = duration;
        sheetScroll.restart();
    }

    onOptionChanged: {
        if (option.length > 0) {
            shownOption = option;
        }
        sheetMotion.stop();
        sheetMotion.to = option.length > 0 ? 1 : 0;
        sheetMotion.duration = Math.round(400 * Math.abs(sheetMotion.to - sheetShown));
        sheetMotion.start();
    }

    NumberAnimation {
        id: sheetMotion
        target: app
        property: "sheetShown"
        easing.type: Easing.InOutSine
        onFinished: {
            if (!app.inOption) {
                app.shownOption = "";
            }
        }
    }

    NumberAnimation {
        id: scrollTop
        target: page
        property: "contentY"
        to: 0
        duration: 400
        easing.type: Easing.InOutSine
    }

    NumberAnimation {
        id: sheetScroll
        target: page
        property: "contentY"
        easing.type: Easing.InOutSine
    }

    function closeOption(): void {
        option = "";
    }

    function navigate(): void {
        if (setting) {
            return;
        }
        if (infoSheet.opened || customizeSheet.opened) {
            infoSheet.close();
            customizeSheet.close();
        } else if (inOption && option === "colours" && coloursSheet.screen !== "landing") {
            coloursSheet.back();
        } else if (inOption) {
            closeOption();
        } else if (applying) {
            forward = false;
            applying = false;
        } else if (history.length > 0) {
            forward = false;
            route = history[history.length - 1];
            history = history.slice(0, -1);
        } else if (app.closable) {
            app.closeRequested();
        }
    }

    function apply(): void {
        if (option === "shortcuts") {
            startConfig.value = stagedStart;
            endConfig.value = stagedEnd;
            closeOption();
            return;
        }
        if (option === "clock") {
            faceConfig.value = stagedFace;
            presetConfig.value = stagedPreset;
            roundConfig.value = stagedRound ? "true" : "false";
            clockColourConfig.value = stagedClockColour;
            toneConfig.value = stagedTone;
            largeConfig.value = stagedLarge ? "true" : "false";
            closeOption();
            return;
        }
        if (option === "icons") {
            originalConfig.value = stagedOriginal ? "true" : "false";
            styleConfig.value = stagedOriginal ? "default" : stagedStyle;
            shapeConfig.value = stagedShape;
            themedConfig.value = !stagedOriginal && stagedStyle === "minimal" ? "true" : "false";
            closeOption();
            return;
        }
        if (option !== "colours" || Appearance.busy || applyBusy) {
            return;
        }
        const colour = previewColour;
        const source = stagedSource;
        const dark = stagedDark;
        const changeColour = colour !== Appearance.colour || source !== currentSource();
        applyButton.busyWidth = applyButton.width;
        applyBusy = true;
        const end = () => {
            app.applyBusy = false;
            if (app.option === "colours") {
                app.closeOption();
            }
        };
        const finish = () => {
            if (!changeColour) {
                end();
                return;
            }
            const done = ok => {
                if (!ok) {
                    app.showMessage(i18n("The colour could not be changed."), "", null);
                }
                end();
            };
            if (source === "wallpaper") {
                Appearance.setWallpaperColour(colour, done);
            } else {
                Appearance.setColour(colour, done);
            }
        };
        if (dark !== Appearance.dark) {
            Appearance.setDark(dark, ok => {
                if (!ok) {
                    app.showMessage(i18n("The theme could not be changed."), "", null);
                }
                finish();
            });
        } else {
            finish();
        }
    }

    Component.onCompleted: readWallpaper()

    Connections {
        target: Appearance
        function onBusyChanged(): void {
            if (!Appearance.busy) {
                if (app.setting && !settle.running) {
                    app.finishApply();
                } else {
                    app.readWallpaper();
                }
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Back, "Esc"]
        enabled: app.route !== "main" || app.inOption
        onActivated: app.navigate()
    }

    component Layer: Item {
        id: layer

        property bool active: false
        property real distance: 30
        property bool entering: active
        property real direction: 1
        property real move: 1

        opacity: entering ? Math.max(0, Math.min(1, (move - 0.35) / 0.65)) : Math.max(0, 1 - move / 0.35)
        visible: opacity > 0
        transform: Translate { x: layer.entering ? layer.distance * layer.direction * (1 - layer.move) : -layer.distance * layer.direction * layer.move }

        onActiveChanged: {
            shift.stop();
            direction = app.forward ? 1 : -1;
            entering = active;
            move = 0;
            shift.start();
        }

        NumberAnimation {
            id: shift
            target: layer
            property: "move"
            to: 1
            duration: 300
            easing.type: Easing.Bezier
            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
        }
    }

    Timer {
        interval: 1000
        running: app.visible
        repeat: true
        onTriggered: app.now = new Date()
    }

    Item {
        id: toolbar
        width: parent.width
        height: 64
        z: 2
        opacity: app.applying ? 0 : 1
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: Math.round(M3.durationLong1 * (app.applying ? 0.35 : 0.65))
                easing.type: Easing.Bezier
                easing.bezierCurve: app.applying ? M3.easingEmphasizedAccelerate : M3.easingEmphasizedDecelerate
            }
        }

        Item {
            id: nav
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: app.closable || app.route !== "main" || app.inOption
            width: 56
            height: 48
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: app.inOption && app.route === "main" ? i18n("Cancel") : i18n("Navigate up")
            Keys.onReturnPressed: app.navigate()

            Rectangle {
                id: navCircle
                anchors.centerIn: parent
                width: 40
                height: 40
                radius: 20
                color: M3.surfaceContainerHighest

                MIcon {
                    anchors.centerIn: parent
                    size: 24
                    source: app.inOption && app.route === "main" ? "window-close" : "go-previous"
                    color: M3.surfaceContent
                }
                MStateLayer {
                    radius: 20
                    color: M3.surfaceContent
                    hovered: navMouse.containsMouse
                    pressed: navMouse.pressed
                    focused: nav.activeFocus
                    pressPoint: Qt.point(navMouse.mouseX - 8, navMouse.mouseY - 4)
                }
            }
            MouseArea {
                id: navMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: app.navigate()
            }
        }

        MText {
            anchors.left: nav.visible ? nav.right : parent.left
            anchors.leftMargin: !nav.visible ? 24 : app.compactBar ? 20 : 8
            anchors.right: applyButton.visible ? applyButton.left : nextButton.visible ? nextButton.left : parent.right
            anchors.rightMargin: app.compactBar ? 12 : 16
            anchors.verticalCenter: parent.verticalCenter
            role: "titleLarge"
            font.pixelSize: app.compactBar ? 20 : M3.titleLarge.pixelSize
            color: M3.surfaceContent
            elide: Text.ElideRight
            text: {
                switch (app.route) {
                case "categories":
                    return i18n("Wallpaper");
                case "collection":
                    return app.collection ? app.collection.name : "";
                case "preview":
                    return i18n("Preview");
                }
                return app.option === "colours" ? i18n("Colors") : app.option === "icons" ? i18n("Icons") : app.option === "clock" ? i18n("Clock") : app.option === "shortcuts" ? i18n("Shortcuts") : i18n("Wallpaper & style");
            }
        }

        MButton {
            id: applyButton
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: app.inOption && app.route === "main"
            enabled: app.applyBusy || (app.canApply && !Appearance.busy)
            variant: "filled"
            property real busyWidth: 0
            width: app.applyBusy ? busyWidth : implicitWidth
            text: app.applyBusy ? "" : i18n("Apply")
            Accessible.name: i18n("Apply")
            onClicked: {
                if (!app.applyBusy) {
                    app.apply();
                }
            }

            MCircularProgress {
                anchors.centerIn: parent
                width: 24
                height: 24
                visible: app.applyBusy
                running: app.applyBusy
                wavy: false
                color: M3.primaryContent
                trackColor: "transparent"
            }
        }

        MButton {
            id: nextButton
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            visible: app.route === "preview"
            variant: "filled"
            text: i18n("Next")
            onClicked: {
                applyView.lockChecked = true;
                applyView.homeChecked = true;
                app.applying = true;
            }
        }
    }

    Layer {
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        active: app.route === "main"

        Flickable {
            id: page
            anchors.fill: parent
            contentWidth: width
            contentHeight: body.height + 24
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

            Item {
                id: body
                width: page.width
                height: header.height + optionList.height * (1 - app.sheetShown) + sheetBox.height * app.sheetShown

                PreviewHeader {
                    id: header
                    width: parent.width
                    height: 530
                    screen: app.screen
                    focused: app.inOption
                    background: app.background
                    lockImage: app.lockImage
                    homeImage: app.homeImage
                    lockScene: app.sceneOf(app.lockPlugin)
                    homeScene: app.sceneOf(app.homePlugin)
                    dark: app.shownOption === "colours" ? app.stagedDark : Appearance.dark
                    swatch: app.shownOption === "colours" ? app.stagedSwatch : ({})
                    iconStyle: app.shownOption !== "icons" ? (app.originalIcons ? "original" : app.iconStyle) : app.stagedOriginal ? "original" : app.stagedStyle
                    iconShape: app.shownOption !== "icons" ? app.iconShape : app.stagedShape
                    clock: app.clockShown
                    onChoose: which => app.screen = which
                    onLockClicked: {
                        if (app.option === "clock") {
                            app.toggleClockShape();
                        }
                    }
                }

                Column {
                    id: optionList
                    x: (parent.width - width) / 2
                    y: header.height
                    width: app.columnWidth
                    opacity: 1 - app.sheetShown
                    visible: app.sheetShown < 1
                    enabled: !app.inOption

                    WallpaperEntry {
                        width: parent.width
                        items: app.suggested
                        onPicked: item => app.openPreview(item)
                        onViewAll: app.go("categories")
                    }

                    Item {
                        width: parent.width
                        height: 4
                    }

                    Column {
                        width: parent.width
                        spacing: 2
                        visible: app.screen === "lock"

                        OptionEntry {
                            width: parent.width
                            first: true
                            title: i18n("Clock")
                            onClicked: app.openOption("clock")

                            MClock {
                                anchors.centerIn: parent
                                now: app.now
                                ticking: false
                                readonly property real fit: Math.min(1, 46 / Math.max(1, implicitWidth), 46 / Math.max(1, implicitHeight))
                                width: app.clockFace === "weather" ? 96 : implicitWidth
                                height: app.clockFace === "weather" ? 96 : implicitHeight
                                scale: app.clockFace === "weather" ? 0.5 : fit
                                face: app.clockFace
                                fontSize: app.clockFace === "weather" ? 40 : 21
                                preset: app.clockPreset
                                round: app.clockRound
                                weather: app.clockWeather
                                mono: true
                                colour: M3.surfaceContent
                                cut: M3.surfaceContainer
                            }
                        }
                        OptionEntry {
                            width: parent.width
                            title: i18n("Shortcuts")
                            description: app.shortcutsSummary()
                            onClicked: app.openOption("shortcuts")

                            Row {
                                anchors.centerIn: parent
                                spacing: 4

                                Repeater {
                                    model: [app.shortcutStart, app.shortcutEnd].filter(kind => kind !== "none")

                                    delegate: MIcon {
                                        required property string modelData
                                        size: 20
                                        source: app.shortcutIcon(modelData)
                                        color: M3.surfaceContent
                                    }
                                }
                                MIcon {
                                    visible: app.shortcutStart === "none" && app.shortcutEnd === "none"
                                    size: 20
                                    source: "kernora-link-off"
                                    color: M3.surfaceContent
                                }
                            }
                        }
                        OptionEntry {
                            width: parent.width
                            large: true
                            hasIcon: false
                            title: i18n("Notifications on lock screen")
                            description: i18n("Manage how notifications appear and what to show")
                            onClicked: Process.startDetached("kernora-settings", ["notifications:LockNotificationsPage.qml"])
                        }
                        OptionEntry {
                            width: parent.width
                            last: true
                            large: true
                            hasIcon: false
                            title: i18n("More lock screen settings")
                            description: i18n("Screen lock, password and when it locks")
                            onClicked: Process.startDetached("kernora-settings", ["privacy"])
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 2
                        visible: app.screen === "home"

                        OptionEntry {
                            width: parent.width
                            first: true
                            title: i18n("Colors")
                            onClicked: app.openOption("colours")

                            ColourOption {
                                anchors.centerIn: parent
                                width: 48
                                height: 48
                                enabled: false
                                colours: {
                                    const entry = app.colourEntry(Appearance.colour);
                                    return entry && entry.previewDark ? (Appearance.dark ? entry.previewDark : entry.previewLight) : [M3.primary, M3.primary, M3.secondaryContainer, M3.tertiary];
                                }
                            }
                        }
                        OptionEntry {
                            width: parent.width
                            title: i18n("Color contrast")
                            description: Appearance.contrast === "high" ? i18nc("contrast", "High")
                                : Appearance.contrast === "medium" ? i18nc("contrast", "Medium") : i18nc("contrast", "Default")
                            onClicked: Process.startDetached("kernora-settings", ["accessibility:ColorContrastPage.qml"])

                            ContrastIcon {
                                anchors.centerIn: parent
                                size: 28
                            }
                        }
                        OptionEntry {
                            width: parent.width
                            last: true
                            title: i18n("Icons")
                            description: app.iconsSummary()
                            onClicked: app.openOption("icons")

                            StyledIcon {
                                anchors.centerIn: parent
                                size: 44
                                names: ["librewolf", "org.kernora.files"]
                                iconStyle: app.originalIcons ? "original" : app.iconStyle
                                shape: app.iconShape
                            }
                        }
                    }
                }

                Column {
                    id: sheetBox
                    width: parent.width
                    y: header.height + (1 - app.sheetShown) * (optionList.height + height)
                    opacity: app.sheetShown
                    visible: app.sheetShown > 0
                    enabled: app.inOption

                    Item {
                        x: (parent.width - width) / 2
                        width: app.columnWidth
                        height: shortcutsSheet.implicitHeight
                        visible: app.shownOption === "shortcuts"

                        ShortcutsSheet {
                            id: shortcutsSheet
                            width: parent.width
                            start: app.stagedStart
                            end: app.stagedEnd
                            onPicked: (slot, kind) => {
                                if (slot === "start") {
                                    app.stagedStart = kind;
                                } else {
                                    app.stagedEnd = kind;
                                }
                            }
                        }
                    }

                    Item {
                        x: (parent.width - width) / 2
                        width: app.columnWidth
                        height: clockSheet.implicitHeight
                        visible: app.shownOption === "clock"

                        ClockSheet {
                            id: clockSheet
                            width: parent.width
                            face: app.stagedFace
                            preset: app.stagedPreset
                            round: app.stagedRound
                            colour: app.stagedClockColour
                            tone: app.stagedTone
                            large: app.stagedLarge
                            themeColours: {
                                const entry = app.colourEntry(Appearance.colour);
                                return entry && entry.previewDark ? (Appearance.dark ? entry.previewDark : entry.previewLight) : [];
                            }
                            onFacePicked: face => app.stagedFace = face
                            onPresetPicked: value => app.stagedPreset = value
                            onColourPicked: id => {
                                app.stagedClockColour = id;
                                app.stagedTone = MClockStyle.defaultTone;
                            }
                            onTonePicked: value => app.stagedTone = value
                            onLargePicked: on => app.stagedLarge = on
                        }
                    }

                    Item {
                        x: (parent.width - width) / 2
                        width: app.columnWidth
                        height: icons.implicitHeight
                        visible: app.shownOption === "icons"

                        IconsSheet {
                            id: icons
                            width: parent.width
                            iconStyle: app.stagedStyle
                            shape: app.stagedShape
                            original: app.stagedOriginal
                            onPickStyle: style => {
                                app.stagedStyle = style;
                                app.stagedOriginal = false;
                            }
                            onPickShape: shape => {
                                app.stagedShape = shape;
                                app.stagedOriginal = false;
                            }
                            onPickOriginal: {
                                app.stagedOriginal = true;
                                app.stagedStyle = "default";
                            }
                        }
                    }

                    Item {
                        x: (parent.width - width) / 2
                        width: app.columnWidth
                        height: coloursSheet.implicitHeight
                        visible: app.shownOption === "colours"

                        ColoursSheet {
                            id: coloursSheet
                            width: parent.width
                            wallpaperColours: app.wallpaperColours
                            colours: app.colours
                            customHue: Appearance.customHue
                            custom: Appearance.customHue >= 0 ? Appearance.customColour(Appearance.customHue) : null
                            colour: app.baseOf(app.stagedColour)
                            style: app.styleOf(app.stagedColour)
                            entry: app.colourEntry(app.stagedColour)
                            source: app.stagedSource
                            dark: app.stagedDark
                            onPick: (id, source) => {
                                app.pickedStyle = "";
                                app.stagedColour = id === app.baseOf(Appearance.colour) && source === app.currentSource() ? Appearance.colour : id;
                                app.stagedSource = source;
                            }
                            onDarkPicked: on => app.stagedDark = on
                            onStylePicked: style => {
                                app.pickedStyle = style;
                                app.stagedColour = app.withStyle(app.baseOf(app.stagedColour), style);
                            }
                            onScreenChanged: {
                                if (app.option === "colours") {
                                    app.revealSheet(targetHeight, 332);
                                }
                            }
                            onCustomPicked: hue => {
                                Appearance.setCustomHue(hue);
                                app.stagedColour = app.withStyle("custom-" + hue, app.pickedStyle || "tonal-spot");
                                app.stagedSource = "preset";
                            }
                        }
                    }
                }
            }
        }
    }

    Layer {
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        active: app.route === "categories"

        CategoriesView {
            anchors.fill: parent
            collections: app.collections
            onChoosePhoto: photoDialog.open()
            onOpenCollection: entry => app.openCollection(entry)
        }
    }

    Layer {
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        active: app.route === "collection"

        CollectionView {
            anchors.fill: parent
            collection: app.collection
            isApplied: item => app.isApplied(item)
            onPicked: item => app.openPreview(item)
        }
    }

    Layer {
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        active: app.route === "preview" && !app.applying

        PreviewView {
            id: previewView
            anchors.fill: parent
            focus: visible
            item: app.previewItem
            clock: app.clockShown
            speed: app.liveSpeed
            animating: app.route === "preview"
            onShowInfo: infoSheet.opened = true
            onCustomize: {
                app.readLiveOptions();
                customizeSheet.opened = true;
            }
        }
    }

    Layer {
        anchors.fill: parent
        distance: 0
        active: app.route === "preview" && app.applying

        ApplyView {
            id: applyView
            anchors.fill: parent
            item: app.previewItem
            clock: app.clockShown
            phase: previewView.phase
            busy: app.setting
            onApply: app.applyWallpaper()
            onCancel: app.applying = false
        }
    }

    property real liveSpeed: 1
    property bool liveCycle: true
    property bool livePause: true

    function readLiveOptions(): void {
        const plugin = previewItem && previewItem.scene ? previewItem.id : "";
        if (plugin.length === 0) {
            return;
        }
        liveSpeed = Number(liveOption(plugin, "Speed", 1));
        liveCycle = String(liveOption(plugin, "ColourCycle", true)) !== "false";
        livePause = String(liveOption(plugin, "PauseWhenCovered", true)) !== "false";
    }

    onPreviewItemChanged: readLiveOptions()

    BottomSheet {
        id: infoSheet
        anchors.fill: parent

        Column {
            x: 24
            width: parent.width - 48
            bottomPadding: 16

            MText {
                width: parent.width
                font.family: M3.typeface
                font.pixelSize: 20
                color: M3.surfaceContent
                wrapMode: Text.Wrap
                text: app.previewItem ? app.previewItem.name : ""
            }
            MText {
                width: parent.width
                visible: text.length > 0
                font.family: M3.typeface
                font.pixelSize: 14
                color: M3.surfaceVariantContent
                wrapMode: Text.Wrap
                text: app.previewItem ? app.collectionOf(app.previewItem) : ""
            }
        }
    }

    component SwitchRow: Item {
        id: row

        property string title
        property string subtitle
        property bool checked: false

        signal toggled(bool on)

        width: parent ? parent.width : 0
        height: Math.max(72, texts.implicitHeight + 24)

        Column {
            id: texts
            anchors.left: parent.left
            anchors.right: rowSwitch.left
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter

            MText {
                width: parent.width
                role: "bodyLarge"
                color: M3.surfaceContent
                wrapMode: Text.Wrap
                text: row.title
            }
            MText {
                width: parent.width
                visible: text.length > 0
                role: "bodyMedium"
                color: M3.surfaceVariantContent
                wrapMode: Text.Wrap
                text: row.subtitle
            }
        }
        MSwitch {
            id: rowSwitch
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: row.title
            checked: row.checked
            onToggled: {
                row.toggled(checked);
                checked = Qt.binding(() => row.checked);
            }
        }
        MouseArea {
            anchors.left: parent.left
            anchors.right: rowSwitch.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            cursorShape: Qt.PointingHandCursor
            onClicked: rowSwitch.toggle()
        }
    }

    BottomSheet {
        id: customizeSheet
        anchors.fill: parent

        Column {
            x: 24
            width: parent.width - 48
            bottomPadding: 16

            MText {
                width: parent.width
                font.family: M3.typeface
                font.pixelSize: 20
                color: M3.surfaceContent
                wrapMode: Text.Wrap
                text: app.previewItem ? app.previewItem.name : ""
            }
            Item {
                width: 1
                height: 16
            }
            MText {
                width: parent.width
                role: "bodyLarge"
                color: M3.surfaceContent
                text: i18n("Speed")
            }
            MSlider {
                width: parent.width
                text: i18n("Speed")
                from: 0.25
                to: 2
                stepSize: 0.25
                value: app.liveSpeed
                formatValue: v => v === 1 ? i18n("Normal") : i18n("%1×", v.toLocaleString(Qt.locale(), "f", 2).replace(/0+$/, "").replace(/[.,]$/, ""))
                onMoved: value => {
                    app.liveSpeed = value;
                    app.setLiveOption(app.previewItem.id, "Speed", value);
                }
            }
            SwitchRow {
                visible: !!app.previewItem && app.previewItem.id === "org.kernora.shapes"
                title: i18n("Changing colours")
                subtitle: i18n("The shapes slowly move through the palette")
                checked: app.liveCycle
                onToggled: on => {
                    app.liveCycle = on;
                    app.setLiveOption(app.previewItem.id, "ColourCycle", on);
                }
            }
            SwitchRow {
                title: i18n("Pause behind windows")
                subtitle: i18n("Saves power while a maximised window covers the desktop")
                checked: app.livePause
                onToggled: on => {
                    app.livePause = on;
                    app.setLiveOption(app.previewItem.id, "PauseWhenCovered", on);
                }
            }
        }
    }

    Dialogs.FileDialog {
        id: photoDialog
        title: i18n("Choose a photo")
        nameFilters: [i18n("Pictures (*.png *.jpg *.jpeg *.webp *.avif *.svg)")]
        currentFolder: Files.standardFolder("pictures")
        onAccepted: {
            const path = String(selectedFile);
            app.openPreview({ name: decodeURIComponent(path.substring(path.lastIndexOf("/") + 1)), image: path, preview: path });
        }
    }
}
