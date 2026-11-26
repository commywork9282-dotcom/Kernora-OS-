/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import QtQuick.Controls as QQC2
import org.kernora.m3
import org.kernora.ui
import org.kernora.system

AppWindow {
    id: app

    width: Math.min(1040, Screen.desktopAvailableWidth - 48)
    height: Math.min(780, Screen.desktopAvailableHeight - 120)
    minimumWidth: 720
    minimumHeight: 560
    color: M3.surfaceContainer
    visible: true
    title: i18n("Wallpaper & style")

    property string screen: "lock"
    property string option: ""
    readonly property bool inOption: option.length > 0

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
    readonly property bool followsWallpaper: Appearance.colourSource === "wallpaper" && wallpaperColourIds.indexOf(Appearance.colour) >= 0

    property string stagedColour: ""
    property string stagedSource: ""
    property bool stagedDark: false
    readonly property var stagedSwatch: {
        const entry = colours.find(c => c.id === stagedColour);
        return entry ? (stagedDark ? entry.dark : entry.light) : ({});
    }
    property bool stagedThemed: false
    property bool stagedOriginal: false
    readonly property bool themedIcons: String(themedConfig.value) === "true" && !originalIcons
    readonly property bool originalIcons: String(originalConfig.value) === "true"
    readonly property bool canApply: option === "colours"
        ? (stagedColour !== Appearance.colour || stagedSource !== currentSource() || stagedDark !== Appearance.dark)
        : option === "icons" ? (stagedThemed !== themedIcons || stagedOriginal !== originalIcons) : false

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

    function iconsSummary(): string {
        const shape = originalIcons ? i18n("Original") : i18n("Circle");
        const theme = themedIcons ? i18n("themed") : i18n("default");
        return i18nc("icon shape, icon theme", "%1, %2", shape, theme);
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

    readonly property var suggested: {
        const list = [];
        if (homeImage.length > 0) {
            list.push({ name: i18n("Current wallpaper"), image: homeImage, preview: homeImage });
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

    function chooseImage(url: url): void {
        const lockFollows = lockImage === homeImage;
        Files.setWallpaper(url);
        Appearance.followWallpaper(String(url), ok => {
            if (!ok) {
                app.showMessage(i18n("The colour could not be changed."), "", null);
            }
        });
        if (lockFollows) {
            Files.setLockScreenWallpaper(url);
        }
        if (Accounts.administrator) {
            Files.syncGreeterBackground("org.kde.image", url);
        }
        homeImage = String(url);
        if (lockFollows) {
            lockImage = homeImage;
        }
    }

    function openOption(name: string): void {
        if (name === "colours") {
            stagedColour = Appearance.colour;
            stagedSource = currentSource();
            stagedDark = Appearance.dark;
        } else if (name === "icons") {
            stagedThemed = themedIcons;
            stagedOriginal = originalIcons;
        }
        option = name;
        page.contentY = 0;
    }

    function closeOption(): void {
        option = "";
    }

    function navigate(): void {
        if (inOption) {
            closeOption();
        } else {
            app.close();
        }
    }

    function apply(): void {
        if (option === "icons") {
            originalConfig.value = stagedOriginal ? "true" : "false";
            themedConfig.value = stagedThemed && !stagedOriginal ? "true" : "false";
            closeOption();
            return;
        }
        if (option !== "colours" || Appearance.busy) {
            return;
        }
        const colour = stagedColour;
        const source = stagedSource;
        const dark = stagedDark;
        const changeColour = colour !== Appearance.colour || source !== currentSource();
        const finish = () => {
            if (!changeColour) {
                return;
            }
            const done = ok => {
                if (!ok) {
                    app.showMessage(i18n("The colour could not be changed."), "", null);
                }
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
        closeOption();
    }

    Component.onCompleted: readWallpaper()

    Connections {
        target: Appearance
        function onBusyChanged(): void {
            if (!Appearance.busy) {
                app.readWallpaper();
            }
        }
    }

    Item {
        id: toolbar
        width: parent.width
        height: 64
        z: 2

        Item {
            id: nav
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            width: 56
            height: 48
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: app.inOption ? i18n("Cancel") : i18n("Navigate up")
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
                    source: app.inOption ? "window-close" : "go-previous"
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
            anchors.left: nav.right
            anchors.leftMargin: 8
            anchors.right: applyButton.left
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            role: "titleLarge"
            color: M3.surfaceContent
            elide: Text.ElideRight
            text: app.option === "colours" ? i18n("Colors") : app.option === "icons" ? i18n("Icons") : i18n("Wallpaper & style")
        }

        MButton {
            id: applyButton
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: app.inOption
            enabled: app.canApply && !Appearance.busy
            variant: "filled"
            text: i18n("Apply")
            onClicked: app.apply()
        }
    }

    Flickable {
        id: page
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentWidth: width
        contentHeight: body.implicitHeight + 24
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        Column {
            id: body
            width: page.width

            PreviewHeader {
                width: parent.width
                height: 530
                screen: app.screen
                focused: app.inOption
                lockImage: app.lockImage
                homeImage: app.homeImage
                lockScene: app.sceneOf(app.lockPlugin)
                homeScene: app.sceneOf(app.homePlugin)
                dark: app.option === "colours" ? app.stagedDark : Appearance.dark
                swatch: app.option === "colours" ? app.stagedSwatch : ({})
                onChoose: which => app.screen = which
            }

            Column {
                x: 16
                width: parent.width - 32
                visible: !app.inOption

                WallpaperEntry {
                    width: parent.width
                    items: app.suggested
                    onPicked: item => app.chooseImage(item.image)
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

                        Column {
                            anchors.centerIn: parent
                            spacing: -6

                            Repeater {
                                model: [Qt.formatTime(new Date(), "hh"), Qt.formatTime(new Date(), "mm")]
                                delegate: MText {
                                    required property string modelData
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    role: "titleLarge"
                                    font.pixelSize: 18
                                    font.weight: Font.Light
                                    color: M3.surfaceContent
                                    text: modelData
                                }
                            }
                        }
                    }
                    OptionEntry {
                        width: parent.width
                        last: true
                        large: true
                        hasIcon: false
                        title: i18n("More lock screen settings")
                        description: i18n("Screen lock, password and when it locks")
                        onClicked: Qt.openUrlExternally("kernora-settings:privacy")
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
                                const entry = app.colours.find(c => c.id === Appearance.colour);
                                return entry ? (Appearance.dark ? entry.previewDark : entry.previewLight) : [M3.primary, M3.primary, M3.secondaryContainer, M3.tertiary];
                            }
                        }
                    }
                    OptionEntry {
                        width: parent.width
                        last: true
                        title: i18n("Icons")
                        description: app.iconsSummary()
                        onClicked: app.openOption("icons")

                        AppGlyph {
                            anchors.centerIn: parent
                            size: 44
                            themed: app.themedIcons
                            original: app.originalIcons
                        }
                    }
                }
            }

            Item {
                x: 16
                width: parent.width - 32
                height: icons.implicitHeight
                visible: app.option === "icons"

                IconsSheet {
                    id: icons
                    width: parent.width
                    themed: app.stagedThemed && !app.stagedOriginal
                    original: app.stagedOriginal
                    onPickThemed: on => app.stagedThemed = on
                    onPickOriginal: on => {
                        app.stagedOriginal = on;
                        if (on) {
                            app.stagedThemed = false;
                        }
                    }
                }
            }

            Item {
                x: 16
                width: parent.width - 32
                height: coloursSheet.implicitHeight
                visible: app.option === "colours"

                ColoursSheet {
                    id: coloursSheet
                    width: parent.width
                    wallpaperColours: app.wallpaperColours
                    colours: app.colours
                    colour: app.stagedColour
                    source: app.stagedSource
                    dark: app.stagedDark
                    onPick: (id, source) => {
                        app.stagedColour = id;
                        app.stagedSource = source;
                    }
                    onDarkPicked: on => app.stagedDark = on
                }
            }
        }
    }
}
